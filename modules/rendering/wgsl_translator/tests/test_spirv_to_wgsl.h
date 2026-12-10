/**************************************************************************/
/*  test_spirv_to_wgsl.h                                                  */

#pragma once

#ifdef MODULE_GLSLANG_ENABLED

#include "../spirv_to_wgsl.h"

#include "backends/webgpu/rendering_shader_container_webgpu.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "systems/rendering/rendering_device_binds.h"
#include "tests/test_macros.h"

#include "modules/rendering/glslang/shader_compile.h"

namespace TestSpirvToWgsl {

using Stage = RenderingDeviceCommons::ShaderStage;

static WgslResult translate_glsl(Stage in_stage, const String &in_source) {
	String error;
	const Vector<uint8_t> spirv = compile_glslang_shader(in_stage, in_source, RenderingDeviceCommons::SHADER_LANGUAGE_VULKAN_VERSION_1_1, RenderingDeviceCommons::SHADER_SPIRV_VERSION_1_3, &error);
	REQUIRE_MESSAGE(error.is_empty(), error.utf8().get_data());
	return spirv_to_wgsl(spirv, WgslOptions());
}

static const char *COMPUTE_DOUBLE = R"(
#version 450
layout(local_size_x = 8, local_size_y = 4, local_size_z = 1) in;
layout(set = 0, binding = 1, std430) buffer Data { float values[]; } data;
void main() {
	uint i = gl_GlobalInvocationID.x;
	data.values[i] = data.values[i] * 2.0;
}
)";

static const char *VERTEX_SCALE = R"(
#version 450
layout(location = 0) in vec3 vertex;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec2 uv_interp;
layout(set = 0, binding = 0, std140) uniform Globals { mat4 projection; } globals;
layout(push_constant, std430) uniform Params { float scale; } params;
void main() {
	uv_interp = uv;
	gl_Position = globals.projection * vec4(vertex * params.scale, 1.0);
}
)";

static const char *FRAGMENT_SAMPLE = R"(
#version 450
layout(location = 0) in vec2 uv_interp;
layout(location = 0) out vec4 frag_color;
layout(set = 0, binding = 1) uniform sampler2D tex;
void main() {
	frag_color = texture(tex, uv_interp);
}
)";

static const char *COMPUTE_FLOW = R"(
#version 450
layout(local_size_x = 1) in;
layout(set = 0, binding = 0, std430) buffer Out { int result[]; } o;
layout(push_constant, std430) uniform P { int n; } p;
void main() {
	int sum = 0;
	for (int i = 0; i < p.n; i++) {
		if ((i & 1) == 0) {
			sum += i;
		} else {
			sum -= 1;
		}
		if (sum > 100) {
			break;
		}
	}
	switch (sum & 3) {
		case 0:
			sum += 1;
			break;
		case 1:
		case 2:
			sum += 2;
			break;
		default:
			sum = 0;
	}
	int j = 0;
	do {
		j++;
		sum += j;
	} while (j < 4);
	o.result[gl_GlobalInvocationID.x] = sum;
}
)";

static const char *COMPUTE_COMPARE_EXCHANGE = R"(
#version 450
layout(local_size_x = 1) in;
layout(set = 0, binding = 0, std430) buffer B { uint v; } b;
void main() {
	atomicCompSwap(b.v, 0u, 1u);
}
)";

static const char *VERTEX_READS_BUFFER = R"(
#version 450
layout(set = 0, binding = 1, std430) buffer Cells { vec4 positions[]; } cells;
void main() {
	gl_Position = cells.positions[gl_VertexIndex];
}
)";

static const char *VERTEX_NO_POSITION = R"(
#version 450
void main() {
}
)";

TEST_CASE("[WGSL] A compute shader keeps its workgroup size and its buffer binding") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_COMPUTE, COMPUTE_DOUBLE);
	CHECK_MESSAGE(r.ok(), r.error.utf8().get_data());
	CHECK(r.code.contains("@compute"));
	CHECK(r.code.contains("@workgroup_size(8, 4, 1)"));
	CHECK(r.code.contains("@group(0) @binding(2)"));
	CHECK(r.code.contains("var<storage, read_write>"));
}

TEST_CASE("[WGSL] A vertex shader gets a uniform buffer and the push constant block at the option place") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_VERTEX, VERTEX_SCALE);
	CHECK_MESSAGE(r.ok(), r.error.utf8().get_data());
	CHECK(r.code.contains("@vertex"));
	CHECK(r.code.contains("@group(0) @binding(0)"));
	CHECK(r.code.contains("@group(0) @binding(999) var<storage, read>"));
	CHECK(r.code.contains("@builtin(position)"));
}

TEST_CASE("[WGSL] Matrix arithmetic, negation, transpose and narrowing translate") {
	const char *bodies[] = {
		"mat4 p = c.m * c.f;",
		"mat4 p = c.m + c.n;",
		"mat4 p = -c.m;",
		"mat4 p = c.m * c.n; p = transpose(p);",
		"mat4 p = mat4(mat3(c.m));",
	};
	for (const char *body : bodies) {
		const String source = String("#version 450\nlayout(location = 0) in vec3 vertex;\n") +
				"layout(push_constant, std430) uniform C { mat4 m; mat4 n; float f; } c;\n" +
				"void main() { " + body + " gl_Position = p * vec4(vertex, 1.0); }\n";
		const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_VERTEX, source);
		CHECK_MESSAGE(r.ok(), vformat("%s: %s", body, r.error).utf8().get_data());
	}
}

TEST_CASE("[WGSL] A buffer that nothing writes is read only, so a vertex stage can use it") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_VERTEX, VERTEX_READS_BUFFER);
	CHECK_MESSAGE(r.ok(), r.error.utf8().get_data());
	CHECK(r.code.contains("var<storage, read>"));
	CHECK(!r.code.contains("read_write"));
}

TEST_CASE("[WGSL] A vertex shader that never writes a position is an error") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_VERTEX, VERTEX_NO_POSITION);
	CHECK(!r.ok());
	CHECK(r.error.contains("position"));
}

TEST_CASE("[WGSL] The push constant place and the vertex flip come from the options") {
	String error;
	const Vector<uint8_t> spirv = compile_glslang_shader(RenderingDeviceCommons::SHADER_STAGE_VERTEX, VERTEX_SCALE, RenderingDeviceCommons::SHADER_LANGUAGE_VULKAN_VERSION_1_1, RenderingDeviceCommons::SHADER_SPIRV_VERSION_1_3, &error);
	WgslOptions options;
	options.push_constant_group = 3;
	options.push_constant_binding = 7;
	const WgslResult placed = spirv_to_wgsl(spirv, options);
	CHECK(placed.code.contains("@group(3) @binding(7)"));
	options.flip_vertex_y = false;
	const WgslResult flat = spirv_to_wgsl(spirv, options);
	CHECK(placed.code != flat.code);
}

TEST_CASE("[WGSL] A combined image sampler becomes a texture and a sampler on neighboring bindings") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, FRAGMENT_SAMPLE);
	CHECK_MESSAGE(r.ok(), r.error.utf8().get_data());
	CHECK(r.code.contains("@fragment"));
	CHECK(r.code.contains("@group(0) @binding(2)"));
	CHECK(r.code.contains("@group(0) @binding(3)"));
	CHECK(r.code.contains("textureSample("));
}

TEST_CASE("[WGSL] Loops, branches and a switch translate to structured WGSL") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_COMPUTE, COMPUTE_FLOW);
	CHECK_MESSAGE(r.ok(), r.error.utf8().get_data());
	CHECK(r.code.contains("loop {"));
	CHECK(r.code.contains("switch ("));
}

static RenderingDeviceCommons::ShaderStageSPIRVData compile_stage(Stage in_stage, const char *in_source) {
	String error;
	RenderingDeviceCommons::ShaderStageSPIRVData data;
	data.shader_stage = in_stage;
	data.spirv = compile_glslang_shader(in_stage, in_source, RenderingDeviceCommons::SHADER_LANGUAGE_VULKAN_VERSION_1_1, RenderingDeviceCommons::SHADER_SPIRV_VERSION_1_3, &error);
	REQUIRE_MESSAGE(error.is_empty(), error.utf8().get_data());
	return data;
}

// The export bakes WGSL into the container and the template reads it back without a translator.
TEST_CASE("[WGSL] The shader baker keeps the WGSL of each stage in the container bytes") {
	const RenderingShaderContainerFormatWebGPU format;
	Ref<RenderingShaderContainer> baked = format.create_container();
	Vector<RenderingDeviceCommons::ShaderStageSPIRVData> stages;
	stages.push_back(compile_stage(RenderingDeviceCommons::SHADER_STAGE_VERTEX, VERTEX_SCALE));
	stages.push_back(compile_stage(RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, FRAGMENT_SAMPLE));
	REQUIRE(baked->set_code_from_spirv("bake_test", stages));

	Ref<RenderingShaderContainer> loaded = format.create_container();
	REQUIRE(loaded->from_bytes(baked->to_bytes()));
	const RenderingShaderContainerWebGPU *webgpu = Object::cast_to<RenderingShaderContainerWebGPU>(loaded.ptr());
	REQUIRE(webgpu != nullptr);
	CHECK(webgpu->get_stage_source(RenderingDeviceCommons::SHADER_STAGE_VERTEX).contains("@vertex"));
	CHECK(webgpu->get_stage_source(RenderingDeviceCommons::SHADER_STAGE_FRAGMENT).contains("@fragment"));
	CHECK(webgpu->get_stage_source(RenderingDeviceCommons::SHADER_STAGE_COMPUTE).is_empty());
}

TEST_CASE("[WGSL] The same input always gives the same text") {
	const WgslResult a = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_COMPUTE, COMPUTE_FLOW);
	const WgslResult b = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_COMPUTE, COMPUTE_FLOW);
	CHECK(a.code == b.code);
}

TEST_CASE("[WGSL] A feature outside the subset is an error that names it, with no text") {
	const WgslResult r = translate_glsl(RenderingDeviceCommons::SHADER_STAGE_COMPUTE, COMPUTE_COMPARE_EXCHANGE);
	CHECK_FALSE(r.ok());
	CHECK(r.error.contains("Atomic"));
	CHECK(r.code.is_empty());
}

// A source that the translator must refuse, and a word the error has to contain.
struct RefusedCase {
	const char *name;
	Stage stage;
	const char *source;
	const char *error;
};

static const RefusedCase REFUSED_CASES[] = {
	{ "infinity cannot be the default of a specialization constant", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(constant_id = 0) const float limit = 1.0 / 0.0;
layout(location = 0) out vec4 color;
void main() { color = vec4(limit); }
)",
			"infinity or NaN" },
	{ "a matrix cannot be an interface variable", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(location = 0) in mat3 m;
layout(location = 0) out vec4 color;
void main() { color = vec4(m[0], 1.0); }
)",
			"matrix" },
	{ "an array of matrices cannot be an interface variable", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(location = 0) in mat3 m[2];
layout(location = 0) out vec4 color;
void main() { color = vec4(m[1][0], 1.0); }
)",
			"matrix" },
	{ "an array of combined image samplers is refused", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 1) uniform sampler2D tex[3];
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() { color = texture(tex[1], uv); }
)",
			"combined image samplers" },
};

TEST_CASE("[WGSL] A shape that WGSL cannot hold is an error with no text") {
	for (const RefusedCase &refused : REFUSED_CASES) {
		const String name = refused.name;
		const WgslResult r = translate_glsl(refused.stage, refused.source);
		CHECK_MESSAGE(!r.ok(), name << ": translated\n"
									<< r.code);
		CHECK_MESSAGE(r.error.contains(refused.error), name << ": " << r.error);
		CHECK_MESSAGE(r.code.is_empty(), name);
	}
}

TEST_CASE("[WGSL] Input that is not SPIR-V is an error") {
	CHECK_FALSE(spirv_to_wgsl(Vector<uint8_t>(), WgslOptions()).ok());

	Vector<uint8_t> wrong_magic;
	wrong_magic.resize(20);
	wrong_magic.fill(0);
	CHECK_FALSE(spirv_to_wgsl(wrong_magic, WgslOptions()).ok());

	String error;
	Vector<uint8_t> truncated = compile_glslang_shader(RenderingDeviceCommons::SHADER_STAGE_COMPUTE, COMPUTE_DOUBLE, RenderingDeviceCommons::SHADER_LANGUAGE_VULKAN_VERSION_1_1, RenderingDeviceCommons::SHADER_SPIRV_VERSION_1_3, &error);
	truncated.resize(truncated.size() - 6);
	CHECK_FALSE(spirv_to_wgsl(truncated, WgslOptions()).ok());
}

static Vector<uint8_t> module_of_words(const Vector<uint32_t> &in_words) {
	Vector<uint8_t> bytes;
	bytes.resize(in_words.size() * 4);
	memcpy(bytes.ptrw(), in_words.ptr(), bytes.size());
	return bytes;
}

TEST_CASE("[WGSL] An id at or above the bound is an error, not a write past the table") {
	const uint32_t function_op = (5u << 16) | 54u;
	const Vector<uint32_t> id_past_bound = { 0x07230203, 0x00010300, 0, 2, 0, function_op, 1, 100, 0, 1 };
	const WgslResult past = spirv_to_wgsl(module_of_words(id_past_bound), WgslOptions());
	CHECK_FALSE(past.ok());
	CHECK(past.error.contains("bound"));

	const Vector<uint32_t> huge_bound = { 0x07230203, 0x00010300, 0, 0xffffffffu, 0, function_op, 1, 2, 0, 1 };
	CHECK_FALSE(spirv_to_wgsl(module_of_words(huge_bound), WgslOptions()).ok());
}

// One GLSL source per translator feature. Each must translate, contain every `present` text and none of the `absent` ones.
struct FeatureCase {
	const char *name;
	Stage stage;
	const char *source;
	const char *present[3];
	const char *absent;
};

static const FeatureCase FEATURE_CASES[] = {
	{ "a subpass input is a texture read at the fragment position", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(input_attachment_index = 0, set = 0, binding = 0) uniform subpassInput input_color;
layout(location = 0) out vec4 color;
void main() { color = subpassLoad(input_color) * 0.5; }
)",
			{ "texture_2d<f32>", "textureLoad(t", "@builtin(position)" }, nullptr },
	{ "a subpass input shares the position input the shader already has", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(input_attachment_index = 0, set = 0, binding = 0) uniform subpassInput input_color;
layout(location = 0) out vec4 color;
void main() { color = subpassLoad(input_color) + vec4(gl_FragCoord.x * 0.001); }
)",
			{ "subpass_position = g", "textureLoad(t", nullptr }, nullptr },
	{ "a resource the stage never names is not declared", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 0) uniform sampler2D unused_texture;
layout(set = 0, binding = 1) uniform sampler2D used_texture;
layout(location = 0) out vec4 color;
void main() { color = texture(used_texture, vec2(0.5)); }
)",
			{ "used_texture", nullptr, nullptr }, "unused_texture" },
	{ "a derivative turns the uniformity check off", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, FRAGMENT_SAMPLE, { "diagnostic(off, derivative_uniformity);", nullptr, nullptr }, nullptr },
	{ "a float built from bits is a call, which WGSL does not fold", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(location = 0) out vec4 color;
const float infinity = 1.0 / 0.0;
void main() { color = vec4(infinity); }
)",
			{ "float_from_bits(2139095040u)", "fn float_from_bits(", nullptr }, nullptr },
	{ "isnan and isinf test the exponent bits", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(location = 0) in float v;
layout(location = 0) out vec4 color;
void main() { color = vec4(isnan(v) ? 1.0 : 0.0, isinf(v) ? 1.0 : 0.0, 0.0, 1.0); }
)",
			{ "0x7fffffffu", "0x7f800000u", nullptr }, nullptr },
	{ "a matrix inverse becomes a helper for its size and no other", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(push_constant, std430) uniform C { mat4 m; mat3 n; } c;
layout(location = 0) in vec4 v;
layout(location = 0) out vec4 color;
void main() { color = inverse(c.m) * v + vec4(inverse(c.n) * v.xyz, 0.0); }
)",
			{ "fn inverse_mat4(", "fn inverse_mat3(", nullptr }, "inverse_mat2" },
	{ "an atomic makes its struct member and its workgroup variable atomic types", RenderingDeviceCommons::SHADER_STAGE_COMPUTE, R"(
#version 450
layout(local_size_x = 4) in;
layout(set = 0, binding = 0, std430) buffer Counts { int count; uint peak; } counts;
shared uint hits;
void main() {
	hits = 0u;
	barrier();
	atomicAdd(hits, 1u);
	int before = atomicAdd(counts.count, 1);
	atomicMax(counts.peak, uint(before));
	counts.peak += hits;
}
)",
			{ "count: atomic<i32>", "hits: atomic<u32>", "atomicAdd(&" }, nullptr },
	{ "a storage image takes its format from the layout", RenderingDeviceCommons::SHADER_STAGE_COMPUTE, R"(
#version 450
layout(local_size_x = 1) in;
layout(set = 0, binding = 1, rg8ui) uniform writeonly uimage2D img;
void main() { imageStore(img, ivec2(0), uvec4(1u)); }
)",
			{ "texture_storage_2d<rg8uint, write>", nullptr, nullptr }, nullptr },
	{ "an array of images gives each element a binding and a constant index picks one", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 3) uniform texture2D tex[4];
layout(set = 0, binding = 4) uniform sampler smp;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() { color = texture(sampler2D(tex[2], smp), uv); }
)",
			{ "@group(0) @binding(150)", "@group(0) @binding(151)", nullptr }, "switch" },
	{ "a dynamic index into an array of images becomes a switch", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 3) uniform texture2D tex[4];
layout(set = 0, binding = 4) uniform sampler smp;
layout(push_constant, std430) uniform C { int i; } c;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() { color = texture(sampler2D(tex[c.i], smp), uv); }
)",
			{ "switch (", "default: {", nullptr }, nullptr },
	{ "an image passed to a function becomes a texture and a sampler parameter", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 1) uniform sampler2D tex;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec4 fetch(sampler2D s, vec2 p) { return texture(s, p); }
void main() { color = fetch(tex, uv); }
)",
			{ ": texture_2d<f32>", ": sampler", nullptr }, nullptr },
	{ "an element of an image array passed to a function names its binding", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 1) uniform texture2D tex[3];
layout(set = 0, binding = 2) uniform sampler smp;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec4 fetch(texture2D t, sampler s, vec2 p) { return texture(sampler2D(t, s), p); }
void main() { color = fetch(tex[1], smp, uv); }
)",
			{ "_1, ", nullptr, nullptr }, "switch" },
	{ "a dynamic image index that a loop body reads gets its switch inside the loop", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 3) uniform texture2D tex[4];
layout(set = 0, binding = 4) uniform sampler smp;
layout(push_constant, std430) uniform C { int i; } c;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
	int j = c.i * 2 + 1;
	vec4 sum = vec4(0.0);
	for (int n = 0; n < 2; n++) {
		sum += texture(sampler2D(tex[j], smp), uv);
	}
	color = sum;
}
)",
			{ "switch (", "default: {", nullptr }, nullptr },
	{ "an input array takes one location for each element", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(location = 0) in vec4 colors[2];
layout(location = 0) out vec4 color;
void main() { color = colors[0] + colors[1]; }
)",
			{ "@location(0)", "@location(1)", nullptr }, nullptr },
	{ "modf fills a struct from the two parts of the built-in", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(location = 0) in float v;
layout(location = 0) out vec4 color;
void main() { float whole; float fraction = modf(v, whole); color = vec4(whole, fraction, 0.0, 1.0); }
)",
			{ "modf(", ".fract", ".whole" }, nullptr },
	{ "a half float is computed as a float", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : enable
layout(location = 0) in float v;
layout(location = 0) out vec4 color;
void main() { float16_t h = float16_t(v) * float16_t(2.5); color = vec4(float(h)); }
)",
			{ "2.5f", nullptr, nullptr }, "f16" },
	{ "a projective compare divides the coordinates and the reference by q", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 1) uniform sampler2DShadow shadow;
layout(location = 0) in vec4 p;
layout(location = 0) out vec4 color;
void main() { color = vec4(textureProj(shadow, p)); }
)",
			{ "textureSampleCompare(", ".xy / ", nullptr }, nullptr },
	{ "a plain read of a depth texture is a texel load", RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, R"(
#version 450
layout(set = 0, binding = 1) uniform texture2D depth_tex;
layout(set = 0, binding = 2) uniform sampler plain;
layout(set = 0, binding = 3) uniform samplerShadow compare;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() { color = texture(sampler2D(depth_tex, plain), uv) + vec4(texture(sampler2DShadow(depth_tex, compare), vec3(uv, 0.5))); }
)",
			{ "textureLoad(", "textureDimensions(", "textureSampleCompare(" }, "textureSample(" },
};

TEST_CASE("[WGSL] Each translator feature gives the expected WGSL") {
	for (const FeatureCase &feature : FEATURE_CASES) {
		const String name = feature.name;
		const WgslResult r = translate_glsl(feature.stage, feature.source);
		CHECK_MESSAGE(r.ok(), name << ": " << r.error);
		for (const char *text : feature.present) {
			const bool found = text == nullptr || r.code.contains(text);
			CHECK_MESSAGE(found, name << ": missing " << String(text) << "\n"
									  << r.code);
		}
		const bool clean = feature.absent == nullptr || !r.code.contains(feature.absent);
		CHECK_MESSAGE(clean, name << ": has " << String(feature.absent) << "\n"
								  << r.code);
	}
}

// The sweeps below are reports on the engine's own shaders. They write one .wgsl per stage to WGSL_DUMP_DIR
// when that is set. This one runs when WGSL_SHADER_DIR names a folder of .glsl files.
static String read_include(const String &in_include, void *in_base) {
	return FileAccess::get_file_as_string(static_cast<String *>(in_base)->path_join(in_include).simplify_path());
}

static void collect_shaders(const String &in_dir_arg, Vector<String> &out_files_arg) {
	Ref<DirAccess> dir = DirAccess::open(in_dir_arg);
	if (dir.is_null()) {
		return;
	}
	for (const String &name : dir->get_directories()) {
		collect_shaders(in_dir_arg.path_join(name), out_files_arg);
	}
	for (const String &name : dir->get_files()) {
		if (name.ends_with(".glsl") && !name.ends_with("_inc.glsl")) {
			out_files_arg.push_back(in_dir_arg.path_join(name));
		}
	}
}

struct SweepTotals {
	int translated = 0;
	int failed = 0;
	int not_compiled = 0;
	HashMap<String, int> reasons;
	String report;
};

static void sweep_stage(const String &in_label, const Vector<uint8_t> &in_spirv, const String &in_dump_dir, SweepTotals &out_totals) {
	const WgslResult r = spirv_to_wgsl(in_spirv, WgslOptions());
	if (!r.ok()) {
		out_totals.failed++;
		out_totals.reasons[r.error]++;
		out_totals.report += in_label + ": " + r.error + "\n";
		return;
	}
	out_totals.translated++;
	if (!in_dump_dir.is_empty()) {
		Ref<FileAccess> file = FileAccess::open(in_dump_dir.path_join(in_label + ".wgsl"), FileAccess::WRITE);
		REQUIRE(file.is_valid());
		file->store_string(r.code);
	}
}

static void sweep_file(const String &in_root, const String &in_path, const String &in_dump_dir, SweepTotals &out_totals) {
	String base = in_path.get_base_dir();
	Ref<RDShaderFile> file;
	file.instantiate();
	file->parse_versions_from_text(FileAccess::get_file_as_string(in_path), String(), read_include, &base);
	const String stem = in_path.trim_prefix(in_root).trim_prefix("/").trim_suffix(".glsl").replace("/", "_");
	for (const Variant &version : file->get_version_list()) {
		const Ref<RDShaderSPIRV> spirv = file->get_spirv(StringName(version));
		for (int stage = 0; stage < RenderingDeviceCommons::SHADER_STAGE_MAX; stage++) {
			const Vector<uint8_t> bytes = spirv->get_stage_bytecode(Stage(stage));
			const String label = stem + "_" + String(version) + "_" + itos(stage);
			if (!bytes.is_empty()) {
				sweep_stage(label, bytes, in_dump_dir, out_totals);
			} else if (!spirv->get_stage_compile_error(Stage(stage)).is_empty()) {
				out_totals.not_compiled++;
				out_totals.report += label + ": glslang: " + spirv->get_stage_compile_error(Stage(stage)).get_slice("\n", 1) + "\n";
			}
		}
	}
}

static void finish_sweep(const SweepTotals &in_totals, const String &in_dump_dir, const String &in_what) {
	print_line(vformat("WGSL sweep: %d translated, %d failed, %d did not compile in glslang, over %s.", in_totals.translated, in_totals.failed, in_totals.not_compiled, in_what));
	for (const KeyValue<String, int> &reason : in_totals.reasons) {
		print_line(vformat("  %d x %s", reason.value, reason.key));
	}
	if (!in_dump_dir.is_empty()) {
		Ref<FileAccess> report = FileAccess::open(in_dump_dir.path_join("report.txt"), FileAccess::WRITE);
		REQUIRE(report.is_valid());
		report->store_string(in_totals.report);
	}
	CHECK(in_totals.translated > 0);
}

TEST_CASE("[WGSL] Report: how many of the engine's own shaders translate") {
	const String root = OS::get_singleton()->get_environment("WGSL_SHADER_DIR");
	if (root.is_empty()) {
		return;
	}
	Vector<String> files;
	collect_shaders(root, files);
	SweepTotals totals;
	const String dump = OS::get_singleton()->get_environment("WGSL_DUMP_DIR");
	for (const String &path : files) {
		sweep_file(root, path, dump, totals);
	}
	finish_sweep(totals, dump, vformat("%d files", files.size()));
}

// The scene shaders need material code, per pipeline defines and nested includes, which only ShaderRD adds.
// A live run dumps their SPIR-V as .spv files, and this report translates each one.
TEST_CASE("[WGSL] Report: how many dumped SPIR-V files translate") {
	const String root = OS::get_singleton()->get_environment("WGSL_SPIRV_DIR");
	if (root.is_empty()) {
		return;
	}
	Ref<DirAccess> dir = DirAccess::open(root);
	REQUIRE(dir.is_valid());
	SweepTotals totals;
	const String dump = OS::get_singleton()->get_environment("WGSL_DUMP_DIR");
	int count = 0;
	for (const String &name : dir->get_files()) {
		if (name.ends_with(".spv")) {
			count++;
			sweep_stage(name.get_basename(), FileAccess::get_file_as_bytes(root.path_join(name)), dump, totals);
		}
	}
	finish_sweep(totals, dump, vformat("%d files", count));
}

} // namespace TestSpirvToWgsl

#endif // MODULE_GLSLANG_ENABLED
