/**************************************************************************/
/*  wgsl_ops.cpp                                                          */

#include "wgsl_emitter.h"

namespace {

struct BinaryOp {
	spv::Op op;
	const char *symbol;
	// 'r' converts the operands to the result type, 's' to signed, 'u' to unsigned, 'n' leaves them.
	char operands;
};

const BinaryOp ARITHMETIC[] = {
	{ spv::Op::OpFAdd, "+", 'r' },
	{ spv::Op::OpIAdd, "+", 'r' },
	{ spv::Op::OpFSub, "-", 'r' },
	{ spv::Op::OpISub, "-", 'r' },
	{ spv::Op::OpFMul, "*", 'r' },
	{ spv::Op::OpIMul, "*", 'r' },
	{ spv::Op::OpFDiv, "/", 'r' },
	{ spv::Op::OpSDiv, "/", 's' },
	{ spv::Op::OpUDiv, "/", 'u' },
	{ spv::Op::OpFRem, "%", 'r' },
	{ spv::Op::OpSRem, "%", 's' },
	{ spv::Op::OpUMod, "%", 'u' },
	{ spv::Op::OpVectorTimesScalar, "*", 'n' },
	{ spv::Op::OpMatrixTimesScalar, "*", 'n' },
	{ spv::Op::OpVectorTimesMatrix, "*", 'n' },
	{ spv::Op::OpMatrixTimesVector, "*", 'n' },
	{ spv::Op::OpMatrixTimesMatrix, "*", 'n' },
	{ spv::Op::OpBitwiseAnd, "&", 'r' },
	{ spv::Op::OpBitwiseOr, "|", 'r' },
	{ spv::Op::OpBitwiseXor, "^", 'r' },
	{ spv::Op::OpLogicalAnd, "&", 'n' },
	{ spv::Op::OpLogicalOr, "|", 'n' },
};

// WGSL has no unordered comparisons, so the unordered forms read the same as the ordered ones.
const BinaryOp COMPARISON[] = {
	{ spv::Op::OpIEqual, "==", 'n' },
	{ spv::Op::OpINotEqual, "!=", 'n' },
	{ spv::Op::OpLogicalEqual, "==", 'n' },
	{ spv::Op::OpLogicalNotEqual, "!=", 'n' },
	{ spv::Op::OpFOrdEqual, "==", 'n' },
	{ spv::Op::OpFUnordEqual, "==", 'n' },
	{ spv::Op::OpFOrdNotEqual, "!=", 'n' },
	{ spv::Op::OpFUnordNotEqual, "!=", 'n' },
	{ spv::Op::OpFOrdLessThan, "<", 'n' },
	{ spv::Op::OpFUnordLessThan, "<", 'n' },
	{ spv::Op::OpFOrdGreaterThan, ">", 'n' },
	{ spv::Op::OpFUnordGreaterThan, ">", 'n' },
	{ spv::Op::OpFOrdLessThanEqual, "<=", 'n' },
	{ spv::Op::OpFUnordLessThanEqual, "<=", 'n' },
	{ spv::Op::OpFOrdGreaterThanEqual, ">=", 'n' },
	{ spv::Op::OpFUnordGreaterThanEqual, ">=", 'n' },
	{ spv::Op::OpSLessThan, "<", 's' },
	{ spv::Op::OpULessThan, "<", 'u' },
	{ spv::Op::OpSGreaterThan, ">", 's' },
	{ spv::Op::OpUGreaterThan, ">", 'u' },
	{ spv::Op::OpSLessThanEqual, "<=", 's' },
	{ spv::Op::OpULessThanEqual, "<=", 'u' },
	{ spv::Op::OpSGreaterThanEqual, ">=", 's' },
	{ spv::Op::OpUGreaterThanEqual, ">=", 'u' },
};

struct CallOp {
	spv::Op op;
	const char *name;
};

// One operand, written as a call.
const CallOp UNARY_CALLS[] = {
	{ spv::Op::OpTranspose, "transpose" },
	{ spv::Op::OpAny, "any" },
	{ spv::Op::OpAll, "all" },
	{ spv::Op::OpBitCount, "countOneBits" },
	{ spv::Op::OpBitReverse, "reverseBits" },
	{ spv::Op::OpDPdx, "dpdx" },
	{ spv::Op::OpDPdy, "dpdy" },
	{ spv::Op::OpFwidth, "fwidth" },
	{ spv::Op::OpDPdxFine, "dpdxFine" },
	{ spv::Op::OpDPdyFine, "dpdyFine" },
	{ spv::Op::OpFwidthFine, "fwidthFine" },
	{ spv::Op::OpDPdxCoarse, "dpdxCoarse" },
	{ spv::Op::OpDPdyCoarse, "dpdyCoarse" },
	{ spv::Op::OpFwidthCoarse, "fwidthCoarse" },
};

struct ExtInstOp {
	uint32_t code;
	const char *name;
	// The scalar type every operand converts to. Empty leaves the operands as they are.
	const char *scalar;
};

// GLSL.std.450 instruction numbers and the WGSL built-in that does the same. A number that is missing has no WGSL form.
const ExtInstOp GLSL_STD_450[] = {
	{ 1, "round", "" },
	{ 2, "round", "" },
	{ 3, "trunc", "" },
	{ 4, "abs", "" },
	{ 5, "abs", "i32" },
	{ 6, "sign", "" },
	{ 7, "sign", "i32" },
	{ 8, "floor", "" },
	{ 9, "ceil", "" },
	{ 10, "fract", "" },
	{ 11, "radians", "" },
	{ 12, "degrees", "" },
	{ 13, "sin", "" },
	{ 14, "cos", "" },
	{ 15, "tan", "" },
	{ 16, "asin", "" },
	{ 17, "acos", "" },
	{ 18, "atan", "" },
	{ 19, "sinh", "" },
	{ 20, "cosh", "" },
	{ 21, "tanh", "" },
	{ 22, "asinh", "" },
	{ 23, "acosh", "" },
	{ 24, "atanh", "" },
	{ 25, "atan2", "" },
	{ 26, "pow", "" },
	{ 27, "exp", "" },
	{ 28, "log", "" },
	{ 29, "exp2", "" },
	{ 30, "log2", "" },
	{ 31, "sqrt", "" },
	{ 32, "inverseSqrt", "" },
	{ 33, "determinant", "" },
	{ 37, "min", "" },
	{ 38, "min", "u32" },
	{ 39, "min", "i32" },
	{ 40, "max", "" },
	{ 41, "max", "u32" },
	{ 42, "max", "i32" },
	{ 43, "clamp", "" },
	{ 44, "clamp", "u32" },
	{ 45, "clamp", "i32" },
	{ 46, "mix", "" },
	{ 48, "step", "" },
	{ 49, "smoothstep", "" },
	{ 50, "fma", "" },
	{ 53, "ldexp", "" },
	{ 54, "pack4x8snorm", "" },
	{ 55, "pack4x8unorm", "" },
	{ 56, "pack2x16snorm", "" },
	{ 57, "pack2x16unorm", "" },
	{ 58, "pack2x16float", "" },
	{ 60, "unpack2x16snorm", "" },
	{ 61, "unpack2x16unorm", "" },
	{ 62, "unpack2x16float", "" },
	{ 63, "unpack4x8snorm", "" },
	{ 64, "unpack4x8unorm", "" },
	{ 66, "length", "" },
	{ 67, "distance", "" },
	{ 68, "cross", "" },
	{ 69, "normalize", "" },
	{ 70, "faceForward", "" },
	{ 71, "reflect", "" },
	{ 72, "refract", "" },
	{ 73, "firstTrailingBit", "" },
	{ 74, "firstLeadingBit", "i32" },
	{ 75, "firstLeadingBit", "u32" },
	{ 79, "min", "" },
	{ 80, "max", "" },
	{ 81, "clamp", "" },
};

const ExtInstOp *find_ext_inst(uint32_t in_code_arg) {
	for (const ExtInstOp &candidate : GLSL_STD_450) {
		if (candidate.code == in_code_arg) {
			return &candidate;
		}
	}
	return nullptr;
}

constexpr uint32_t EXT_LDEXP = 53;
constexpr uint32_t EXT_MATRIX_INVERSE = 34;
constexpr uint32_t EXT_MODF_STRUCT = 36;
constexpr uint32_t UNDEFINED_COMPONENT = 0xFFFFFFFF;
const char COMPONENTS[] = "xyzw";

template <typename T, size_t N>
const T *find_entry(const T (&in_table_arg)[N], spv::Op in_op) {
	for (const T &entry : in_table_arg) {
		if (entry.op == in_op) {
			return &entry;
		}
	}
	return nullptr;
}

String operand_scalar(char in_code_arg) {
	if (in_code_arg == 's') {
		return "i32";
	}
	return in_code_arg == 'u' ? "u32" : "";
}

bool is_distance_builtin(const SpirvModule &in_module, uint32_t in_struct, uint32_t in_member) {
	if (!in_module.has_decoration(in_struct, spv::Decoration::BuiltIn, int(in_member))) {
		return false;
	}
	const spv::BuiltIn builtin = spv::BuiltIn(in_module.decoration_argument(in_struct, spv::Decoration::BuiltIn, int(in_member)));
	return builtin == spv::BuiltIn::ClipDistance || builtin == spv::BuiltIn::CullDistance;
}

} // namespace

// A compare and exchange is left out. WGSL's returns a struct and may fail without cause, so a loop has to wrap it.
const char *atomic_function(spv::Op in_op) {
	switch (in_op) {
		case spv::Op::OpAtomicLoad:
			return "atomicLoad";
		case spv::Op::OpAtomicStore:
			return "atomicStore";
		case spv::Op::OpAtomicExchange:
			return "atomicExchange";
		case spv::Op::OpAtomicIAdd:
			return "atomicAdd";
		case spv::Op::OpAtomicISub:
			return "atomicSub";
		case spv::Op::OpAtomicSMin:
		case spv::Op::OpAtomicUMin:
			return "atomicMin";
		case spv::Op::OpAtomicSMax:
		case spv::Op::OpAtomicUMax:
			return "atomicMax";
		case spv::Op::OpAtomicAnd:
			return "atomicAnd";
		case spv::Op::OpAtomicOr:
			return "atomicOr";
		case spv::Op::OpAtomicXor:
			return "atomicXor";
		default:
			return nullptr;
	}
}

void WgslEmitter::emit_value(const SpirvInstruction &in_inst, const String &in_expr) {
	const uint32_t id = in_inst.operand(1);
	line(hoisted.has(id) ? "_" + number(id) + " = " + in_expr + ";" : "let _" + number(id) + " = " + in_expr + ";");
}

String WgslEmitter::place(uint32_t in_id_arg) {
	const String *local = places.getptr(in_id_arg);
	if (local != nullptr) {
		return *local;
	}
	const String *global = global_names.getptr(in_id_arg);
	if (global != nullptr) {
		return *global;
	}
	if (module.op_of(in_id_arg) == spv::Op::OpFunctionParameter) {
		return "(*p" + number(in_id_arg) + ")";
	}
	fail("A pointer is used that this translator cannot follow.");
	return "_";
}

// A parameter is already a pointer. Anything else is a place that needs its address taken.
String WgslEmitter::pointer_argument(uint32_t in_id_arg) {
	if (module.op_of(in_id_arg) == spv::Op::OpFunctionParameter) {
		return "p" + number(in_id_arg);
	}
	return "&" + place(in_id_arg);
}

String WgslEmitter::operand_as(uint32_t in_id_arg, const String &in_scalar) {
	return in_scalar.is_empty() ? value(in_id_arg) : convert(value(in_id_arg), value_type(in_id_arg), in_scalar, true);
}

// An operation on a converted operand yields the converted type. This puts the result back to the type SPIR-V declared.
String WgslEmitter::retype(const String &in_expr, uint32_t in_type_arg, const String &in_computed) {
	if (scalar_name(component_type(in_type_arg)) == in_computed) {
		return in_expr;
	}
	return "bitcast<" + type_name(in_type_arg) + ">(" + in_expr + ")";
}

void WgslEmitter::emit_instruction(const SpirvInstruction &in_inst) {
	switch (in_inst.op) {
		case spv::Op::OpNop:
		case spv::Op::OpUndef:
		case spv::Op::OpSampledImage:
		case spv::Op::OpImage:
			// Images and samplers are followed by the scan, so these write nothing.
			return;
		case spv::Op::OpVariable: {
			const String name = ident("v", in_inst.operand(1));
			places[in_inst.operand(1)] = name;
			const String initial = in_inst.count > 3 ? " = " + const_expr(in_inst.operand(3)) : String();
			line("var " + name + ": " + type_name(pointee(in_inst.operand(0))) + initial + ";");
			return;
		}
		case spv::Op::OpLoad:
		case spv::Op::OpStore:
		case spv::Op::OpCopyMemory:
		case spv::Op::OpArrayLength:
			emit_memory(in_inst);
			return;
		case spv::Op::OpAccessChain:
		case spv::Op::OpInBoundsAccessChain:
			emit_access_chain(in_inst);
			return;
		case spv::Op::OpFunctionCall:
			emit_call(in_inst);
			return;
		case spv::Op::OpCompositeInsert:
		case spv::Op::OpVectorInsertDynamic:
			emit_insert(in_inst);
			return;
		case spv::Op::OpControlBarrier:
		case spv::Op::OpMemoryBarrier:
			emit_barrier(in_inst);
			return;
		case spv::Op::OpDemoteToHelperInvocation:
			line("discard;");
			return;
		default:
			break;
	}
	if (in_inst.op >= spv::Op::OpImageSampleImplicitLod && in_inst.op <= spv::Op::OpImageQuerySamples) {
		emit_image(in_inst);
		return;
	}
	if (is_glsl_instruction(in_inst, EXT_MODF_STRUCT)) {
		emit_modf(in_inst);
		return;
	}
	if (atomic_function(in_inst.op) != nullptr) {
		emit_atomic(in_inst);
		return;
	}
	const String expr = pure_expr(in_inst);
	if (expr.is_empty()) {
		fail(describe(in_inst) + " is not supported.");
		return;
	}
	emit_value(in_inst, expr);
}

// An atomic works on the value in memory, so it is its own statement and never folds into an expression.
void WgslEmitter::emit_atomic(const SpirvInstruction &in_inst) {
	const bool store = in_inst.op == spv::Op::OpAtomicStore;
	const uint32_t pointer = in_inst.operand(store ? 0 : 2);
	String args = "&" + place(pointer);
	if (store || in_inst.count > 5) {
		args += ", " + operand_as(in_inst.operand(store ? 3 : 5), scalar_name(pointee(value_type(pointer))));
	}
	const String call = String(atomic_function(in_inst.op)) + "(" + args + ")";
	if (store) {
		line(call + ";");
	} else {
		emit_value(in_inst, call);
	}
}

bool WgslEmitter::is_glsl_instruction(const SpirvInstruction &in_inst, uint32_t in_code_arg) const {
	const String *set = in_inst.op == spv::Op::OpExtInst ? module.imports.getptr(in_inst.operand(2)) : nullptr;
	return set != nullptr && *set == "GLSL.std.450" && in_inst.operand(3) == in_code_arg;
}

// The WGSL built-in returns a struct of its own, so its two members fill the one SPIR-V declared.
void WgslEmitter::emit_modf(const SpirvInstruction &in_inst) {
	const String parts = "_" + number(in_inst.operand(1)) + "_modf";
	line("let " + parts + " = modf(" + value(in_inst.operand(4)) + ");");
	emit_value(in_inst, type_name(in_inst.operand(0)) + "(" + parts + ".fract, " + parts + ".whole)");
}

void WgslEmitter::emit_memory(const SpirvInstruction &in_inst) {
	switch (in_inst.op) {
		case spv::Op::OpLoad:
			if (!origins.has(in_inst.operand(1))) {
				const String source = place(in_inst.operand(2));
				emit_value(in_inst, is_atomic_pointer(in_inst.operand(2)) ? "atomicLoad(&" + source + ")" : source);
			}
			return;
		case spv::Op::OpStore:
			if (is_atomic_pointer(in_inst.operand(0))) {
				line("atomicStore(&" + place(in_inst.operand(0)) + ", " + value(in_inst.operand(1)) + ");");
			} else {
				line(place(in_inst.operand(0)) + " = " + value(in_inst.operand(1)) + ";");
			}
			return;
		case spv::Op::OpCopyMemory:
			line(place(in_inst.operand(0)) + " = " + place(in_inst.operand(1)) + ";");
			return;
		default: {
			const uint32_t block = pointee(value_type(in_inst.operand(2)));
			emit_value(in_inst, "arrayLength(&" + place(in_inst.operand(2)) + "." + member_name(block, in_inst.operand(3)) + ")");
			return;
		}
	}
}

// Walks a chain of indices through the type and writes them as one access path. An access chain
// takes ids and starts at the third operand. A composite extract takes literals and starts at the fourth.
String WgslEmitter::member_path(uint32_t in_type_arg, const SpirvInstruction &in_inst, uint32_t in_first, bool in_literal) {
	String path;
	uint32_t type = in_type_arg;
	for (uint32_t i = in_first; i < in_inst.count; i++) {
		const SpirvInstruction &t = module.defs[type];
		const uint32_t operand = in_inst.operand(i);
		if (t.op == spv::Op::OpTypeStruct) {
			if (!in_literal && module.op_of(operand) != spv::Op::OpConstant) {
				fail("A struct member needs a constant index.");
				break;
			}
			const uint32_t member = in_literal ? operand : module.defs[operand].operand(2);
			if (is_distance_builtin(module, type, member)) {
				fail("Clip and cull distances are not supported.");
			}
			path += "." + member_name(type, member);
			type = t.operand(1 + member);
		} else if (t.op == spv::Op::OpTypeVector && in_literal) {
			path += String(".") + String::chr(COMPONENTS[operand & 3]);
			type = t.operand(1);
		} else {
			path += "[" + (in_literal ? number(operand) : value(operand)) + "]";
			type = t.operand(1);
		}
	}
	return path;
}

void WgslEmitter::emit_access_chain(const SpirvInstruction &in_inst) {
	const uint32_t base = in_inst.operand(2);
	places[in_inst.operand(1)] = place(base) + member_path(pointee(value_type(base)), in_inst, 3, false);
}

// The element of an image array that a call passes along, when the index is not a constant.
const WgslOrigin *WgslEmitter::dynamic_element_argument(const SpirvInstruction &in_inst) const {
	for (uint32_t i = 3; i < in_inst.count; i++) {
		const WgslOrigin *element = element_pointers.getptr(in_inst.operand(i));
		if (element != nullptr && module.op_of(element->index) != spv::Op::OpConstant) {
			return element;
		}
	}
	return nullptr;
}

// An element of an image array is a binding of its own, so the call names it. `in_switched` is the
// id of the index that the surrounding switch has resolved to `in_element`, or zero outside a switch.
String WgslEmitter::call_text(const SpirvInstruction &in_inst, uint32_t in_element, uint32_t in_switched) {
	String args;
	for (uint32_t i = 3; i < in_inst.count; i++) {
		const uint32_t id = in_inst.operand(i);
		const WgslOrigin *element = element_pointers.getptr(id);
		if (element != nullptr) {
			const bool fixed = module.op_of(element->index) == spv::Op::OpConstant;
			if (!fixed && element->index != in_switched) {
				fail("A call that passes two image array elements with different dynamic indexes is not supported.");
			}
			const WgslTarget target = target_of(*element, fixed ? module.defs[element->index].operand(2) : in_element);
			append_argument(args, element->sampler == 0 ? target.texture : target.texture + ", " + target.sampler);
		} else if (is_resource_pointer(id)) {
			append_argument(args, resource_arguments(id));
		} else {
			append_argument(args, module.op_of(value_type(id)) == spv::Op::OpTypePointer ? pointer_argument(id) : value(id));
		}
	}
	return ident("f", in_inst.operand(2)) + "(" + args + ")";
}

void WgslEmitter::emit_call(const SpirvInstruction &in_inst) {
	const WgslOrigin *dynamic = dynamic_element_argument(in_inst);
	const bool returns = module.op_of(in_inst.operand(0)) != spv::Op::OpTypeVoid;
	if (dynamic == nullptr) {
		const String call = call_text(in_inst, 0, 0);
		if (returns) {
			emit_value(in_inst, call);
		} else {
			line(call + ";");
		}
		return;
	}
	// The same switch as an image operation uses. The last element also takes an index out of range.
	const String result = "_" + number(in_inst.operand(1));
	if (returns && !hoisted.has(in_inst.operand(1))) {
		line("var " + result + ": " + type_name(in_inst.operand(0)) + ";");
	}
	const uint32_t count = resource_count(dynamic->image);
	open("switch (" + operand_as(dynamic->index, "u32") + ") {");
	for (uint32_t i = 0; i < count; i++) {
		open(i + 1 == count ? String("default: {") : "case " + number(i) + "u: {");
		line((returns ? result + " = " : String()) + call_text(in_inst, i, dynamic->index) + ";");
		close();
	}
	close();
}

// WGSL has no functional insert, so the result is a copy that one part is written into.
void WgslEmitter::emit_insert(const SpirvInstruction &in_inst) {
	const uint32_t id = in_inst.operand(1);
	const uint32_t type = in_inst.operand(0);
	const bool dynamic = in_inst.op == spv::Op::OpVectorInsertDynamic;
	const uint32_t composite = dynamic ? in_inst.operand(2) : in_inst.operand(3);
	const uint32_t object = dynamic ? in_inst.operand(3) : in_inst.operand(2);
	const String path = dynamic ? "[" + value(in_inst.operand(4)) + "]" : member_path(type, in_inst, 4, true);
	const String name = "_" + number(id);
	line(hoisted.has(id) ? name + " = " + value(composite) + ";" : "var " + name + ": " + type_name(type) + " = " + value(composite) + ";");
	line(name + path + " = " + value(object) + ";");
}

// WGSL has one barrier for workgroup memory and one for storage. A memory only barrier uses them too.
void WgslEmitter::emit_barrier(const SpirvInstruction &in_inst) {
	const uint32_t semantics_id = in_inst.operand(in_inst.op == spv::Op::OpControlBarrier ? 2 : 1);
	if (module.op_of(semantics_id) != spv::Op::OpConstant) {
		fail("A barrier needs constant memory semantics.");
		return;
	}
	const uint32_t semantics = module.defs[semantics_id].operand(2);
	const uint32_t workgroup = uint32_t(spv::MemorySemanticsMask::WorkgroupMemory);
	const uint32_t storage = uint32_t(spv::MemorySemanticsMask::UniformMemory) | uint32_t(spv::MemorySemanticsMask::ImageMemory);
	if ((semantics & workgroup) != 0 || (semantics & storage) == 0) {
		line("workgroupBarrier();");
	}
	if ((semantics & storage) != 0) {
		line("storageBarrier();");
	}
}

String WgslEmitter::pure_expr(const SpirvInstruction &in_inst) {
	String expr = arithmetic_expr(in_inst);
	expr = expr.is_empty() ? comparison_expr(in_inst) : expr;
	expr = expr.is_empty() ? conversion_expr(in_inst) : expr;
	expr = expr.is_empty() ? shift_expr(in_inst) : expr;
	expr = expr.is_empty() ? unary_expr(in_inst) : expr;
	expr = expr.is_empty() ? bit_field_expr(in_inst) : expr;
	expr = expr.is_empty() ? composite_expr(in_inst) : expr;
	return expr.is_empty() && in_inst.op == spv::Op::OpExtInst ? ext_inst_expr(in_inst) : expr;
}

String WgslEmitter::arithmetic_expr(const SpirvInstruction &in_inst) {
	const BinaryOp *entry = find_entry(ARITHMETIC, in_inst.op);
	if (entry == nullptr) {
		return String();
	}
	const uint32_t type = in_inst.operand(0);
	const String scalar = entry->operands == 'r' ? scalar_name(component_type(type)) : operand_scalar(entry->operands);
	const String expr = "(" + operand_as(in_inst.operand(2), scalar) + " " + entry->symbol + " " + operand_as(in_inst.operand(3), scalar) + ")";
	return scalar.is_empty() ? expr : retype(expr, type, scalar);
}

String WgslEmitter::comparison_expr(const SpirvInstruction &in_inst) {
	const BinaryOp *entry = find_entry(COMPARISON, in_inst.op);
	if (entry == nullptr) {
		return String();
	}
	const String scalar = operand_scalar(entry->operands);
	return "(" + operand_as(in_inst.operand(2), scalar) + " " + entry->symbol + " " + operand_as(in_inst.operand(3), scalar) + ")";
}

String WgslEmitter::conversion_expr(const SpirvInstruction &in_inst) {
	const uint32_t type = in_inst.operand(0);
	const uint32_t source = in_inst.operand(2);
	switch (in_inst.op) {
		case spv::Op::OpConvertFToS:
		case spv::Op::OpConvertFToU:
			return type_name(type) + "(" + value(source) + ")";
		case spv::Op::OpConvertSToF:
			return type_name(type) + "(" + operand_as(source, "i32") + ")";
		case spv::Op::OpConvertUToF:
			return type_name(type) + "(" + operand_as(source, "u32") + ")";
		case spv::Op::OpFConvert:
			// A 16 bit float and a 32 bit one share a WGSL type.
			return value(source);
		case spv::Op::OpBitcast:
			return type_name(type) == type_name(value_type(source)) ? value(source) : "bitcast<" + type_name(type) + ">(" + value(source) + ")";
		default:
			return String();
	}
}

// A shift amount is always unsigned in WGSL. A logical right shift needs an unsigned base and an arithmetic one a signed base.
String WgslEmitter::shift_expr(const SpirvInstruction &in_inst) {
	const uint32_t type = in_inst.operand(0);
	String symbol = ">>";
	String scalar;
	if (in_inst.op == spv::Op::OpShiftRightLogical) {
		scalar = "u32";
	} else if (in_inst.op == spv::Op::OpShiftRightArithmetic) {
		scalar = "i32";
	} else if (in_inst.op == spv::Op::OpShiftLeftLogical) {
		symbol = "<<";
		scalar = scalar_name(component_type(type));
	} else {
		return String();
	}
	const String expr = "(" + operand_as(in_inst.operand(2), scalar) + " " + symbol + " " + operand_as(in_inst.operand(3), "u32") + ")";
	return retype(expr, type, scalar);
}

String WgslEmitter::unary_expr(const SpirvInstruction &in_inst) {
	const uint32_t type = in_inst.operand(0);
	const uint32_t a = in_inst.operand(2);
	const CallOp *call = find_entry(UNARY_CALLS, in_inst.op);
	if (call != nullptr) {
		return String(call->name) + "(" + value(a) + ")";
	}
	switch (in_inst.op) {
		case spv::Op::OpCopyObject:
			return value(a);
		case spv::Op::OpSNegate:
			return retype("(-" + operand_as(a, "i32") + ")", type, "i32");
		case spv::Op::OpFNegate:
			return "(-" + value(a) + ")";
		case spv::Op::OpNot:
			return "(~" + value(a) + ")";
		case spv::Op::OpLogicalNot:
			return "(!" + value(a) + ")";
		case spv::Op::OpDot:
			return "dot(" + value(a) + ", " + value(in_inst.operand(3)) + ")";
		case spv::Op::OpIsNan:
		case spv::Op::OpIsInf:
			return float_class_expr(in_inst);
		case spv::Op::OpSMod:
			return signed_mod_expr(in_inst);
		case spv::Op::OpCopyLogical:
			return logical_copy_expr(value(a), type, value_type(a));
		case spv::Op::OpFMod:
			// GLSL mod takes the sign of the divisor, WGSL % takes the sign of the dividend.
			return "(" + value(a) + " - " + value(in_inst.operand(3)) + " * floor(" + value(a) + " / " + value(in_inst.operand(3)) + "))";
		case spv::Op::OpSelect:
			return "select(" + value(in_inst.operand(4)) + ", " + value(in_inst.operand(3)) + ", " + value(a) + ")";
		default:
			return String();
	}
}

// WGSL has no isnan or isinf, so the exponent bits are tested.
String WgslEmitter::float_class_expr(const SpirvInstruction &in_inst) {
	const uint32_t count = component_count(in_inst.operand(0));
	const String bits = count == 1 ? String("u32") : "vec" + number(count) + "<u32>";
	const String magnitude = "(bitcast<" + bits + ">(" + value(in_inst.operand(2)) + ") & " + bits + "(0x7fffffffu))";
	return "(" + magnitude + (in_inst.op == spv::Op::OpIsNan ? " > " : " == ") + bits + "(0x7f800000u))";
}

// Two types with the same members and different decorations are two structs in WGSL, so a copy goes member by member.
String WgslEmitter::logical_copy_expr(const String &in_source, uint32_t in_to, uint32_t in_from) {
	if (type_name(in_to) == type_name(in_from)) {
		return in_source;
	}
	const SpirvInstruction &to = module.defs[in_to];
	const SpirvInstruction &from = module.defs[in_from];
	String args;
	if (to.op == spv::Op::OpTypeStruct) {
		for (uint32_t i = 0; i + 1 < to.count; i++) {
			append_argument(args, logical_copy_expr(in_source + "." + member_name(in_from, i), to.operand(1 + i), from.operand(1 + i)));
		}
	} else if (to.op == spv::Op::OpTypeArray) {
		for (uint32_t i = 0; i < array_length(to.operand(2)); i++) {
			append_argument(args, logical_copy_expr(in_source + "[" + number(i) + "]", to.operand(1), from.operand(1)));
		}
	} else {
		fail("A logical copy between these types is not supported.");
		return in_source;
	}
	return type_name(in_to) + "(" + args + ")";
}

// WGSL % takes the sign of the dividend and SMod takes the sign of the divisor.
String WgslEmitter::signed_mod_expr(const SpirvInstruction &in_inst) {
	const uint32_t count = component_count(in_inst.operand(0));
	const String type = count == 1 ? String("i32") : "vec" + number(count) + "<i32>";
	const String divisor = operand_as(in_inst.operand(3), "i32");
	const String rem = "(" + operand_as(in_inst.operand(2), "i32") + " % " + divisor + ")";
	const String differs = "((" + rem + " != " + type + "()) & ((" + rem + " ^ " + divisor + ") < " + type + "()))";
	return retype("select(" + rem + ", " + rem + " + " + divisor + ", " + differs + ")", in_inst.operand(0), "i32");
}

// The offset and the count of a bit field are unsigned in WGSL.
String WgslEmitter::bit_field_expr(const SpirvInstruction &in_inst) {
	const bool insert = in_inst.op == spv::Op::OpBitFieldInsert;
	if (!insert && in_inst.op != spv::Op::OpBitFieldSExtract && in_inst.op != spv::Op::OpBitFieldUExtract) {
		return String();
	}
	const uint32_t type = in_inst.operand(0);
	const String offset = operand_as(in_inst.operand(insert ? 4 : 3), "u32");
	const String count = operand_as(in_inst.operand(insert ? 5 : 4), "u32");
	switch (in_inst.op) {
		case spv::Op::OpBitFieldInsert:
			return "insertBits(" + value(in_inst.operand(2)) + ", " + value(in_inst.operand(3)) + ", " + offset + ", " + count + ")";
		case spv::Op::OpBitFieldSExtract:
			return retype("extractBits(" + operand_as(in_inst.operand(2), "i32") + ", " + offset + ", " + count + ")", type, "i32");
		case spv::Op::OpBitFieldUExtract:
			return retype("extractBits(" + operand_as(in_inst.operand(2), "u32") + ", " + offset + ", " + count + ")", type, "u32");
		default:
			return String();
	}
}

String WgslEmitter::composite_expr(const SpirvInstruction &in_inst) {
	switch (in_inst.op) {
		case spv::Op::OpCompositeConstruct: {
			String args;
			for (uint32_t i = 2; i < in_inst.count; i++) {
				append_argument(args, value(in_inst.operand(i)));
			}
			return type_name(in_inst.operand(0)) + "(" + args + ")";
		}
		case spv::Op::OpCompositeExtract:
			return value(in_inst.operand(2)) + member_path(value_type(in_inst.operand(2)), in_inst, 3, true);
		case spv::Op::OpVectorExtractDynamic:
			return value(in_inst.operand(2)) + "[" + value(in_inst.operand(3)) + "]";
		case spv::Op::OpVectorShuffle:
			return swizzle_expr(in_inst);
		default:
			return String();
	}
}

// A shuffle of one source is a swizzle. A shuffle of two writes each component out.
String WgslEmitter::swizzle_expr(const SpirvInstruction &in_inst) {
	const uint32_t first_count = component_count(value_type(in_inst.operand(2)));
	String letters;
	String list;
	bool uses_first = false;
	bool uses_second = false;
	for (uint32_t i = 4; i < in_inst.count; i++) {
		const uint32_t index = in_inst.operand(i) == UNDEFINED_COMPONENT ? 0 : in_inst.operand(i);
		const bool second = index >= first_count;
		const String letter = String::chr(COMPONENTS[(second ? index - first_count : index) & 3]);
		uses_first = uses_first || !second;
		uses_second = uses_second || second;
		letters += letter;
		append_argument(list, value(in_inst.operand(second ? 3 : 2)) + "." + letter);
	}
	if (uses_first != uses_second) {
		return value(in_inst.operand(uses_first ? 2 : 3)) + "." + letters;
	}
	return type_name(in_inst.operand(0)) + "(" + list + ")";
}

String WgslEmitter::matrix_inverse_expr(const SpirvInstruction &in_inst) {
	const uint32_t size = module.defs[in_inst.operand(0)].operand(2);
	inverse_sizes |= 1u << size;
	return "inverse_mat" + number(size) + "(" + value(in_inst.operand(4)) + ")";
}

String WgslEmitter::ext_inst_expr(const SpirvInstruction &in_inst) {
	const String *set = module.imports.getptr(in_inst.operand(2));
	if (set == nullptr || *set != "GLSL.std.450") {
		fail("An extended instruction set other than GLSL.std.450 is not supported.");
		return String();
	}
	const uint32_t code = in_inst.operand(3);
	if (code == EXT_MATRIX_INVERSE) {
		return matrix_inverse_expr(in_inst);
	}
	const ExtInstOp *entry = find_ext_inst(code);
	if (entry == nullptr) {
		fail("The GLSL.std.450 instruction " + number(code) + " is not supported.");
		return String();
	}
	const String scalar = entry->scalar;
	String args;
	for (uint32_t i = 4; i < in_inst.count; i++) {
		append_argument(args, operand_as(in_inst.operand(i), code == EXT_LDEXP && i == 5 ? String("i32") : scalar));
	}
	const String call = String(entry->name) + "(" + args + ")";
	return scalar.is_empty() ? call : retype(call, in_inst.operand(0), scalar);
}

// An operation on constants reads like the same operation on values. The operand words are rearranged
// so the result type and id come first, like a plain instruction.
String WgslEmitter::spec_op_expr(const SpirvInstruction &in_inst) {
	LocalVector<uint32_t> words;
	words.push_back(in_inst.operand(0));
	words.push_back(in_inst.operand(1));
	for (uint32_t i = 3; i < in_inst.count; i++) {
		words.push_back(in_inst.operand(i));
	}
	SpirvInstruction inner;
	inner.op = spv::Op(in_inst.operand(2));
	inner.words = words.ptr();
	inner.count = words.size();
	const String expr = pure_expr(inner);
	if (expr.is_empty()) {
		fail(describe(inner) + " is not supported in a specialization constant.");
		return "0";
	}
	return expr;
}
