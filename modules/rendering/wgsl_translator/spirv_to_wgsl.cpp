/**************************************************************************/
/*  spirv_to_wgsl.cpp                                                     */

#include "spirv_to_wgsl.h"

#include "wgsl_emitter.h"

namespace {
const char HELPER_FLOAT_FROM_BITS[] = R"(fn float_from_bits(b: u32) -> f32 {
	return bitcast<f32>(b);
}

)";

// Cofactor forms. The 3x3 and 4x4 ones need no loops and no branches.
const char HELPER_INVERSE_2[] = R"(fn inverse_mat2(m: mat2x2<f32>) -> mat2x2<f32> {
	let det = m[0][0] * m[1][1] - m[1][0] * m[0][1];
	return mat2x2<f32>(vec2<f32>(m[1][1], -m[0][1]), vec2<f32>(-m[1][0], m[0][0])) * (1.0 / det);
}

)";

const char HELPER_INVERSE_3[] = R"(fn inverse_mat3(m: mat3x3<f32>) -> mat3x3<f32> {
	let r0 = cross(m[1], m[2]);
	let r1 = cross(m[2], m[0]);
	let r2 = cross(m[0], m[1]);
	return transpose(mat3x3<f32>(r0, r1, r2)) * (1.0 / dot(m[0], r0));
}

)";

const char HELPER_INVERSE_4[] = R"(fn inverse_mat4(m: mat4x4<f32>) -> mat4x4<f32> {
	let a = m[0].xyz;
	let b = m[1].xyz;
	let c = m[2].xyz;
	let d = m[3].xyz;
	var s = cross(a, b);
	var t = cross(c, d);
	var u = a * m[1].w - b * m[0].w;
	var v = c * m[3].w - d * m[2].w;
	let inv_det = 1.0 / (dot(s, v) + dot(t, u));
	s *= inv_det;
	t *= inv_det;
	u *= inv_det;
	v *= inv_det;
	let r0 = cross(b, v) + t * m[1].w;
	let r1 = cross(v, a) - t * m[0].w;
	let r2 = cross(d, u) + s * m[3].w;
	let r3 = cross(u, c) - s * m[2].w;
	return mat4x4<f32>(
			vec4<f32>(r0.x, r1.x, r2.x, r3.x),
			vec4<f32>(r0.y, r1.y, r2.y, r3.y),
			vec4<f32>(r0.z, r1.z, r2.z, r3.z),
			vec4<f32>(-dot(b, t), dot(a, t), -dot(d, s), dot(c, s)));
}

)";
} // namespace

WgslResult WgslEmitter::emit() {
	scan_resources();
	declare_globals();
	for (const SpirvFunction &function : module.functions) {
		emit_function(function);
	}
	if (module.entry_points.is_empty()) {
		fail("The module has no entry point.");
	}
	for (uint32_t i = 0; i < module.entry_points.size(); i++) {
		emit_entry_point(i);
	}
	WgslResult result;
	if (error.is_empty()) {
		result.code = assemble();
	} else {
		result.error = error;
	}
	return result;
}

// WGSL allows module scope declarations in any order, so the pieces only need to be joined.
String WgslEmitter::assemble() const {
	// GLSL lets a derivative sit in non uniform control flow. WGSL rejects that unless the check is off.
	const String directive = uses_derivatives ? "diagnostic(off, derivative_uniformity);\n\n" : String();
	return directive + consts + (consts.is_empty() ? String() : String("\n")) + structs + globals + "\n" + helper_functions() + functions + entries;
}

String WgslEmitter::helper_functions() const {
	String helpers = uses_float_bits ? String(HELPER_FLOAT_FROM_BITS) : String();
	helpers += (inverse_sizes & (1u << 2)) != 0 ? String(HELPER_INVERSE_2) : String();
	helpers += (inverse_sizes & (1u << 3)) != 0 ? String(HELPER_INVERSE_3) : String();
	helpers += (inverse_sizes & (1u << 4)) != 0 ? String(HELPER_INVERSE_4) : String();
	return helpers;
}

WgslResult spirv_to_wgsl(const Vector<uint8_t> &in_spirv, const WgslOptions &in_options) {
	SpirvModule module;
	WgslResult result;
	if (!module.parse(in_spirv, result.error)) {
		return result;
	}
	return WgslEmitter(module, in_options).emit();
}
