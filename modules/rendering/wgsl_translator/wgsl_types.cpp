/**************************************************************************/
/*  wgsl_types.cpp                                                        */

#include "wgsl_emitter.h"

#include "core/math/math_funcs.h"
#include "core/string/char_utils.h"

#include <cmath>
#include <cstdio>

void WgslEmitter::fail(const String &p_what) {
	if (error.is_empty()) {
		error = p_what;
	}
}

String WgslEmitter::describe(const SpirvInstruction &p_inst) const {
	return String(spv::OpToString(p_inst.op));
}

// A debug name only helps a reader, so anything that is not a plain identifier character goes.
static String clean_name(const String &p_name) {
	String clean;
	for (int i = 0; i < p_name.length(); i++) {
		if (is_ascii_alphanumeric_char(p_name[i]) || p_name[i] == '_') {
			clean += p_name[i];
		}
	}
	return clean.is_empty() ? clean : "_" + clean;
}

// The id keeps every name unique and keeps WGSL keywords out.
String WgslEmitter::ident(const char *p_prefix, uint32_t p_id) const {
	return String(p_prefix) + number(p_id) + clean_name(module.name(p_id));
}

// Struct members, entry point interface places and access chains all name a member the same way.
String WgslEmitter::member_name(uint32_t p_struct, uint32_t p_index) const {
	return "m" + number(p_index) + clean_name(module.name(p_struct, int(p_index)));
}

uint32_t WgslEmitter::value_type(uint32_t p_id) const {
	if (p_id >= module.defs.size()) {
		return 0;
	}
	bool has_result = false;
	bool has_type = false;
	spv::HasResultAndType(module.defs[p_id].op, &has_result, &has_type);
	return has_type ? module.defs[p_id].operand(0) : 0;
}

uint32_t WgslEmitter::component_type(uint32_t p_type) const {
	const SpirvInstruction &t = module.defs[p_type];
	if (t.op == spv::Op::OpTypeMatrix) {
		return component_type(t.operand(1));
	}
	return t.op == spv::Op::OpTypeVector ? t.operand(1) : p_type;
}

uint32_t WgslEmitter::component_count(uint32_t p_type) const {
	const SpirvInstruction &t = module.defs[p_type];
	return t.op == spv::Op::OpTypeVector ? t.operand(2) : 1;
}

String WgslEmitter::scalar_name(uint32_t p_scalar_type) {
	const SpirvInstruction &t = module.defs[p_scalar_type];
	if (t.op == spv::Op::OpTypeBool) {
		return "bool";
	}
	if (t.op == spv::Op::OpTypeInt && t.operand(1) == 32) {
		return t.operand(2) != 0 ? "i32" : "u32";
	}
	// WGSL has f16 only behind a device feature. The shaders that ask for it do so to save work, so it is computed as f32.
	if (t.op == spv::Op::OpTypeFloat && (t.operand(1) == 32 || t.operand(1) == 16)) {
		return "f32";
	}
	fail(String("Only 32 bit scalars are supported, found ") + describe(t) + " of width " + number(t.operand(1)) + ".");
	return "f32";
}

String WgslEmitter::with_component(uint32_t p_type, const String &p_component) {
	const uint32_t count = component_count(p_type);
	return count == 1 ? p_component : "vec" + number(count) + "<" + p_component + ">";
}

String WgslEmitter::convert(const String &p_expr, uint32_t p_type, const String &p_component, bool p_bitcast) {
	if (scalar_name(component_type(p_type)) == p_component) {
		return p_expr;
	}
	const String target = with_component(p_type, p_component);
	return p_bitcast ? "bitcast<" + target + ">(" + p_expr + ")" : target + "(" + p_expr + ")";
}

String WgslEmitter::address_space(spv::StorageClass p_class) {
	switch (p_class) {
		case spv::StorageClass::Function:
			return "function";
		case spv::StorageClass::Private:
			return "private";
		case spv::StorageClass::Workgroup:
			return "workgroup";
		default:
			fail(String("A pointer into the ") + spv::StorageClassToString(p_class) + " storage class cannot be passed in WGSL.");
			return "function";
	}
}

uint32_t WgslEmitter::array_length(uint32_t p_length_id) {
	const SpirvInstruction &c = module.defs[p_length_id];
	if (c.op != spv::Op::OpConstant) {
		fail("An array length that comes from a specialization constant is not supported.");
		return 1;
	}
	return c.operand(2);
}

String WgslEmitter::type_name(uint32_t p_id) {
	const String *cached = type_cache.getptr(p_id);
	if (cached != nullptr) {
		return *cached;
	}
	const String name = build_type_name(p_id);
	type_cache[p_id] = name;
	return name;
}

String WgslEmitter::build_type_name(uint32_t p_id) {
	const SpirvInstruction &t = module.defs[p_id];
	switch (t.op) {
		case spv::Op::OpTypeVoid:
			return String();
		case spv::Op::OpTypeBool:
		case spv::Op::OpTypeInt:
		case spv::Op::OpTypeFloat:
			return scalar_name(p_id);
		case spv::Op::OpTypeVector:
			return "vec" + number(t.operand(2)) + "<" + scalar_name(t.operand(1)) + ">";
		case spv::Op::OpTypeMatrix: {
			const SpirvInstruction &column = module.defs[t.operand(1)];
			return "mat" + number(t.operand(2)) + "x" + number(column.operand(2)) + "<" + scalar_name(column.operand(1)) + ">";
		}
		case spv::Op::OpTypeArray:
			return "array<" + type_name(t.operand(1)) + ", " + number(array_length(t.operand(2))) + ">";
		case spv::Op::OpTypeRuntimeArray:
			return "array<" + type_name(t.operand(1)) + ">";
		case spv::Op::OpTypeStruct:
			return declare_struct(p_id);
		case spv::Op::OpTypePointer:
			return "ptr<" + address_space(spv::StorageClass(t.operand(1))) + ", " + type_name(t.operand(2)) + ">";
		default:
			fail(String("The type ") + describe(t) + " has no WGSL form here.");
			return "f32";
	}
}

static uint32_t round_up(uint32_t p_align, uint32_t p_value) {
	return (p_value + p_align - 1) / p_align * p_align;
}

uint32_t WgslEmitter::array_stride(uint32_t p_array_type) {
	const SpirvInstruction &t = module.defs[p_array_type];
	const WgslLayout element = layout_of(t.operand(1));
	const uint32_t stride = round_up(element.align, element.size);
	const uint32_t declared = module.decoration_argument(p_array_type, spv::Decoration::ArrayStride);
	if (declared != stride) {
		fail("An array has a stride of " + number(declared) + " bytes in SPIR-V but WGSL packs it at " + number(stride) + ". A float array in a std140 block is the usual cause.");
	}
	if (uniform_layout && stride % 16 != 0) {
		fail("An array in a uniform block needs a stride that is a multiple of 16, this one has " + number(stride) + ".");
	}
	return stride;
}

WgslLayout WgslEmitter::layout_of(uint32_t p_type) {
	const SpirvInstruction &t = module.defs[p_type];
	WgslLayout layout;
	switch (t.op) {
		case spv::Op::OpTypeInt:
		case spv::Op::OpTypeFloat:
			if (t.operand(1) != 32) {
				fail("A buffer member that is not 32 bits wide is not supported.");
			}
			layout.size = 4;
			layout.align = 4;
			break;
		case spv::Op::OpTypeVector: {
			const uint32_t count = t.operand(2);
			layout.size = count * 4;
			layout.align = count == 2 ? 8 : 16;
			break;
		}
		case spv::Op::OpTypeMatrix: {
			const WgslLayout column = layout_of(t.operand(1));
			layout.align = column.align;
			layout.size = t.operand(2) * round_up(column.align, column.size);
			break;
		}
		case spv::Op::OpTypeArray:
			layout.align = layout_of(t.operand(1)).align;
			layout.size = array_length(t.operand(2)) * array_stride(p_type);
			break;
		case spv::Op::OpTypeRuntimeArray:
			layout.align = layout_of(t.operand(1)).align;
			layout.size = array_stride(p_type);
			break;
		case spv::Op::OpTypeStruct: {
			const uint32_t count = t.count - 1;
			uint32_t end = 0;
			for (uint32_t i = 0; i < count; i++) {
				const WgslLayout member = layout_of(t.operand(1 + i));
				layout.align = MAX(layout.align, member.align);
				end = module.decoration_argument(p_type, spv::Decoration::Offset, int(i)) + member.size;
			}
			layout.align = uniform_layout ? round_up(16, layout.align) : layout.align;
			layout.size = round_up(layout.align, end);
			break;
		}
		default:
			fail(String("The type ") + describe(t) + " cannot sit in a buffer.");
			break;
	}
	return layout;
}

String WgslEmitter::declare_struct(uint32_t p_id) {
	const SpirvInstruction &t = module.defs[p_id];
	const String name = ident("S", p_id);
	type_cache[p_id] = name;
	const uint32_t count = t.count - 1;
	const bool laid_out = count > 0 && module.has_decoration(p_id, spv::Decoration::Offset, 0);
	String body;
	uint32_t previous_end = 0;
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t member_type = t.operand(1 + i);
		String attribute;
		if (laid_out) {
			const WgslLayout layout = layout_of(member_type);
			const uint32_t offset = module.decoration_argument(p_id, spv::Decoration::Offset, int(i));
			const uint32_t natural = round_up(layout.align, previous_end);
			if (module.has_decoration(p_id, spv::Decoration::RowMajor, int(i))) {
				fail("A row major matrix member is not supported, WGSL matrices are column major.");
			}
			if (offset < natural || offset % layout.align != 0) {
				fail("Member " + number(i) + " of " + name + " sits at byte " + number(offset) + " but WGSL needs a multiple of " + number(layout.align) + " from " + number(natural) + ".");
			}
			previous_end = offset + layout.size;
			if (i + 1 < count) {
				const uint32_t next = module.decoration_argument(p_id, spv::Decoration::Offset, int(i + 1));
				if (next > previous_end) {
					attribute = "@size(" + number(next - offset) + ") ";
					previous_end = next;
				}
			}
		}
		const String type = type_name(member_type);
		body += "\t" + attribute + member_name(p_id, i) + ": " + (atomic_members.has(member_key(p_id, i)) ? "atomic<" + type + ">" : type) + ",\n";
	}
	structs += "struct " + name + " {\n" + body + "};\n\n";
	return name;
}

// Floats print with nine digits so they read back to the same value.
String WgslEmitter::float_literal(float p_value) {
	if (!std::isfinite(p_value)) {
		// WGSL folds an infinity or a NaN written as a constant into an error. A call on the bits is not folded.
		uint32_t bits;
		memcpy(&bits, &p_value, sizeof(bits));
		uses_float_bits = true;
		return "float_from_bits(" + number(bits) + "u)";
	}
	char buffer[32];
	snprintf(buffer, sizeof(buffer), "%.9g", double(p_value));
	String text = buffer;
	if (!text.contains(".") && !text.contains("e")) {
		text += ".0";
	}
	text += "f";
	return p_value < 0.0f ? "(" + text + ")" : text;
}

String WgslEmitter::constant_literal(const SpirvInstruction &p_const) {
	const SpirvInstruction &type = module.defs[p_const.operand(0)];
	const uint32_t bits = p_const.operand(2);
	if (type.op == spv::Op::OpTypeFloat && type.operand(1) == 32) {
		float f;
		memcpy(&f, &bits, sizeof(f));
		return float_literal(f);
	}
	if (type.op == spv::Op::OpTypeFloat && type.operand(1) == 16) {
		return float_literal(Math::half_to_float(uint16_t(bits)));
	}
	if (type.op == spv::Op::OpTypeInt && type.operand(1) == 32) {
		if (type.operand(2) == 0) {
			return number(bits) + "u";
		}
		const int32_t v = int32_t(bits);
		if (v == INT32_MIN) {
			return "(-2147483647i - 1i)";
		}
		return v < 0 ? "(-" + number(uint32_t(-v)) + "i)" : number(bits) + "i";
	}
	fail(String("Only 32 bit constants are supported, found ") + describe(type) + ".");
	return "0";
}

bool WgslEmitter::is_constant(uint32_t p_id) const {
	switch (module.op_of(p_id)) {
		case spv::Op::OpConstant:
		case spv::Op::OpConstantTrue:
		case spv::Op::OpConstantFalse:
		case spv::Op::OpConstantNull:
		case spv::Op::OpConstantComposite:
		case spv::Op::OpSpecConstant:
		case spv::Op::OpSpecConstantTrue:
		case spv::Op::OpSpecConstantFalse:
		case spv::Op::OpSpecConstantComposite:
		case spv::Op::OpSpecConstantOp:
		case spv::Op::OpUndef:
			return true;
		default:
			return false;
	}
}

String WgslEmitter::zero(uint32_t p_type) {
	return type_name(p_type) + "()";
}

// A call is not a const-expression, and a bitcast to infinity is an error there too, so a module scope declaration cannot start from a non-finite value.
void WgslEmitter::check_module_initializer(const String &p_expr, const String &p_name) {
	if (p_expr.contains("float_from_bits(")) {
		fail("The initial value of " + p_name + " is infinity or NaN, which WGSL cannot write in a module scope declaration.");
	}
}

String WgslEmitter::const_expr(uint32_t p_id) {
	const String *cached = const_cache.getptr(p_id);
	if (cached != nullptr) {
		return *cached;
	}
	const String expr = build_const_expr(module.defs[p_id]);
	const_cache[p_id] = expr;
	return expr;
}

// A specialization constant becomes an `override`, so the pipeline can set it. Everything else is an inline literal.
String WgslEmitter::build_const_expr(const SpirvInstruction &p_const) {
	const uint32_t id = p_const.operand(1);
	switch (p_const.op) {
		case spv::Op::OpConstantTrue:
			return "true";
		case spv::Op::OpConstantFalse:
			return "false";
		case spv::Op::OpConstant:
			return constant_literal(p_const);
		case spv::Op::OpConstantNull:
		case spv::Op::OpUndef:
			return zero(p_const.operand(0));
		case spv::Op::OpConstantComposite:
		case spv::Op::OpSpecConstantComposite: {
			String args;
			for (uint32_t i = 2; i < p_const.count; i++) {
				args += String(i > 2 ? ", " : "") + const_expr(p_const.operand(i));
			}
			return type_name(p_const.operand(0)) + "(" + args + ")";
		}
		case spv::Op::OpSpecConstantOp:
			return spec_op_expr(p_const);
		case spv::Op::OpSpecConstantTrue:
		case spv::Op::OpSpecConstantFalse:
		case spv::Op::OpSpecConstant: {
			const String name = ident("sc", id);
			String initial = p_const.op == spv::Op::OpSpecConstantTrue ? "true" : "false";
			if (p_const.op == spv::Op::OpSpecConstant) {
				initial = constant_literal(p_const);
				check_module_initializer(initial, name);
			}
			const String attribute = module.has_decoration(id, spv::Decoration::SpecId) ? "@id(" + number(module.decoration_argument(id, spv::Decoration::SpecId)) + ") " : String();
			consts += attribute + "override " + name + ": " + type_name(p_const.operand(0)) + " = " + initial + ";\n";
			return name;
		}
		default:
			fail(String("Not a constant: ") + describe(p_const));
			return "0";
	}
}

String WgslEmitter::value(uint32_t p_id) {
	if (is_constant(p_id)) {
		return const_expr(p_id);
	}
	const spv::Op op = module.op_of(p_id);
	if (op == spv::Op::OpFunctionParameter) {
		return "a" + number(p_id);
	}
	if (op == spv::Op::OpPhi) {
		return "phi" + number(p_id);
	}
	return "_" + number(p_id);
}
