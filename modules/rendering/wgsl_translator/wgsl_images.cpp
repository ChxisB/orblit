/**************************************************************************/
/*  wgsl_images.cpp                                                       */

#include "wgsl_emitter.h"

namespace {

constexpr uint32_t OPERAND_BIAS = uint32_t(spv::ImageOperandsMask::Bias);
constexpr uint32_t OPERAND_LOD = uint32_t(spv::ImageOperandsMask::Lod);
constexpr uint32_t OPERAND_GRAD = uint32_t(spv::ImageOperandsMask::Grad);
constexpr uint32_t OPERAND_CONST_OFFSET = uint32_t(spv::ImageOperandsMask::ConstOffset);
constexpr uint32_t OPERAND_OFFSET = uint32_t(spv::ImageOperandsMask::Offset);
constexpr uint32_t OPERAND_SAMPLE = uint32_t(spv::ImageOperandsMask::Sample);
// SignExtend and ZeroExtend widen a texel to 32 bits, which WGSL does by itself. They take no operand.
constexpr uint32_t OPERAND_EXTEND = uint32_t(spv::ImageOperandsMask::SignExtend) | uint32_t(spv::ImageOperandsMask::ZeroExtend);
// ConstOffsets and MinLod have no WGSL form, so they are left out and fail as an unknown mask.
constexpr uint32_t OPERANDS_KNOWN = OPERAND_BIAS | OPERAND_LOD | OPERAND_GRAD | OPERAND_CONST_OFFSET | OPERAND_OFFSET | OPERAND_SAMPLE | OPERAND_EXTEND;

// The swizzle that cuts the spatial part off an arrayed coordinate, and the letter of the layer, by spatial size.
const char *const SPATIAL[] = { "", ".x", ".xy", ".xyz" };
const char *const LAYER[] = { ".x", ".y", ".z", ".w" };

const char *const READ_DEPTH_TAIL = ", 0.0f, 0.0f, 1.0f)";

uint32_t spatial_components(spv::Dim in_dim) {
	switch (in_dim) {
		case spv::Dim::Dim1D:
			return 1;
		case spv::Dim::Dim2D:
			return 2;
		default:
			return 3;
	}
}

bool is_dref(spv::Op in_op) {
	return in_op == spv::Op::OpImageSampleDrefImplicitLod || in_op == spv::Op::OpImageSampleDrefExplicitLod || in_op == spv::Op::OpImageDrefGather ||
			in_op == spv::Op::OpImageSampleProjDrefImplicitLod || in_op == spv::Op::OpImageSampleProjDrefExplicitLod;
}

bool is_projective(spv::Op in_op) {
	return in_op >= spv::Op::OpImageSampleProjImplicitLod && in_op <= spv::Op::OpImageSampleProjDrefExplicitLod;
}

bool is_gather(spv::Op in_op) {
	return in_op == spv::Op::OpImageGather || in_op == spv::Op::OpImageDrefGather;
}

const char *sample_function(spv::Op in_op, const WgslImageOperands &in_operands) {
	switch (in_op) {
		case spv::Op::OpImageGather:
			return "textureGather";
		case spv::Op::OpImageDrefGather:
			return "textureGatherCompare";
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleProjDrefImplicitLod:
			return "textureSampleCompare";
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageSampleProjDrefExplicitLod:
			return "textureSampleCompareLevel";
		default:
			break;
	}
	if (in_operands.bias != 0) {
		return "textureSampleBias";
	}
	if (in_operands.grad_x != 0) {
		return "textureSampleGrad";
	}
	return in_operands.lod != 0 ? "textureSampleLevel" : "textureSample";
}

} // namespace

void WgslEmitter::emit_image(const SpirvInstruction &in_inst) {
	const WgslOrigin *origin = origin_of(in_inst.operand(in_inst.op == spv::Op::OpImageWrite ? 0 : 2));
	if (origin == nullptr) {
		return;
	}
	if (origin->index != 0 && module.op_of(origin->index) != spv::Op::OpConstant) {
		emit_switched_image(in_inst, *origin);
		return;
	}
	const WgslTarget target = target_of(*origin, origin->index == 0 ? 0 : module.defs[origin->index].operand(2));
	if (in_inst.op == spv::Op::OpImageWrite) {
		line(image_store_text(in_inst, target));
		return;
	}
	const String expr = image_text(in_inst, target);
	if (expr.is_empty()) {
		fail(describe(in_inst) + " is not supported.");
		return;
	}
	emit_value(in_inst, expr);
}

// WGSL has no array of textures that an index can pick from, so each element is a binding of its own.
// An index that is not a constant becomes a switch. The last element also takes an index out of range.
void WgslEmitter::emit_switched_image(const SpirvInstruction &in_inst, const WgslOrigin &in_origin) {
	const bool store = in_inst.op == spv::Op::OpImageWrite;
	const String result = "_" + number(in_inst.operand(1));
	if (!store && !hoisted.has(in_inst.operand(1))) {
		line("var " + result + ": " + type_name(in_inst.operand(0)) + ";");
	}
	const uint32_t count = resource_count(in_origin.image);
	open("switch (" + operand_as(in_origin.index, "u32") + ") {");
	for (uint32_t i = 0; i < count; i++) {
		const WgslTarget target = target_of(in_origin, i);
		open(i + 1 == count ? String("default: {") : "case " + number(i) + "u: {");
		if (store) {
			line(image_store_text(in_inst, target));
		} else {
			const String expr = image_text(in_inst, target);
			if (expr.is_empty()) {
				fail(describe(in_inst) + " is not supported.");
			}
			line(result + " = " + expr + ";");
		}
		close();
	}
	close();
}

String WgslEmitter::image_store_text(const SpirvInstruction &in_inst, const WgslTarget &in_target) {
	String layer;
	String args = in_target.texture + ", " + texture_coordinates(in_target.info, in_inst.operand(1), layer);
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	append_argument(args, value(in_inst.operand(2)));
	return "textureStore(" + args + ");";
}

// The expression for an instruction that yields a value. An empty string means the instruction is not an image one.
String WgslEmitter::image_text(const SpirvInstruction &in_inst, const WgslTarget &in_target) {
	switch (in_inst.op) {
		case spv::Op::OpImageSampleImplicitLod:
		case spv::Op::OpImageSampleExplicitLod:
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageSampleProjImplicitLod:
		case spv::Op::OpImageSampleProjExplicitLod:
		case spv::Op::OpImageSampleProjDrefImplicitLod:
		case spv::Op::OpImageSampleProjDrefExplicitLod:
		case spv::Op::OpImageGather:
		case spv::Op::OpImageDrefGather:
			return image_sample_expr(in_inst, in_target);
		case spv::Op::OpImageFetch:
		case spv::Op::OpImageRead:
			return image_texel_expr(in_inst, in_target);
		case spv::Op::OpImageQuerySizeLod:
		case spv::Op::OpImageQuerySize:
		case spv::Op::OpImageQueryLevels:
		case spv::Op::OpImageQuerySamples:
			return image_query_expr(in_inst, in_target);
		default:
			return String();
	}
}

WgslTarget WgslEmitter::target_of(const WgslOrigin &in_origin, uint32_t in_element) const {
	WgslTarget target;
	target.texture = texture_name(in_origin.image) + (in_origin.index == 0 ? String() : "_" + number(in_element));
	target.sampler = sampler_name(in_origin.sampler);
	target.info = var_image_info(in_origin.image);
	target.depth = is_depth_texture(in_origin.image, target.info);
	return target;
}

// Reads the optional operands in the order SPIR-V stores them, which is the order of their mask bits.
WgslImageOperands WgslEmitter::image_operands(const SpirvInstruction &in_inst, uint32_t in_mask_index) {
	WgslImageOperands result;
	const uint32_t mask = in_inst.operand(in_mask_index);
	if ((mask & ~OPERANDS_KNOWN) != 0) {
		fail(describe(in_inst) + " has image operands that are not supported.");
	}
	uint32_t next = in_mask_index + 1;
	if ((mask & OPERAND_BIAS) != 0) {
		result.bias = in_inst.operand(next++);
	}
	if ((mask & OPERAND_LOD) != 0) {
		result.lod = in_inst.operand(next++);
	}
	if ((mask & OPERAND_GRAD) != 0) {
		result.grad_x = in_inst.operand(next++);
		result.grad_y = in_inst.operand(next++);
	}
	if ((mask & (OPERAND_CONST_OFFSET | OPERAND_OFFSET)) != 0) {
		result.offset = in_inst.operand(next++);
	}
	if ((mask & OPERAND_SAMPLE) != 0) {
		result.sample = in_inst.operand(next++);
	}
	return result;
}

const WgslOrigin *WgslEmitter::origin_of(uint32_t in_id_arg) {
	const WgslOrigin *origin = origins.getptr(in_id_arg);
	if (origin == nullptr || origin->image == 0) {
		fail("An image operation uses a texture that does not come from a global resource.");
		return nullptr;
	}
	return origin;
}

WgslImageInfo WgslEmitter::var_image_info(uint32_t in_var_arg) const {
	const uint32_t type = resource_type(in_var_arg);
	return image_info(module.op_of(type) == spv::Op::OpTypeSampledImage ? module.defs[type].operand(1) : type);
}

String WgslEmitter::constant_operand(uint32_t in_id_arg) {
	if (!is_constant(in_id_arg)) {
		fail("An image operand that must be constant is not.");
		return "0";
	}
	return const_expr(in_id_arg);
}

// WGSL takes the layer of an array texture apart from the coordinates. A float layer rounds to the nearest.
String WgslEmitter::texture_coordinates(const WgslImageInfo &in_info, uint32_t in_coord, String &out_layer) {
	const String coord = value(in_coord);
	out_layer = String();
	if (!in_info.arrayed) {
		return coord;
	}
	const uint32_t spatial = spatial_components(in_info.dim);
	const String layer = coord + LAYER[spatial];
	out_layer = scalar_name(component_type(value_type(in_coord))) == "f32" ? "i32(floor(" + layer + " + 0.5f))" : layer;
	return coord + SPATIAL[spatial];
}

// A projective sample divides the coordinates and the reference by the component after the coordinates. An array texture has no projective form.
String WgslEmitter::projected_coordinates(const WgslImageInfo &in_info, uint32_t in_coord) {
	const uint32_t spatial = spatial_components(in_info.dim);
	return "(" + value(in_coord) + SPATIAL[spatial] + " / " + value(in_coord) + LAYER[spatial] + ")";
}

String WgslEmitter::projected_reference(const WgslImageInfo &in_info, const SpirvInstruction &in_inst) {
	return "(" + value(in_inst.operand(4)) + " / " + value(in_inst.operand(3)) + LAYER[spatial_components(in_info.dim)] + ")";
}

// The operand that sits between the layer and the offset: the bias, the reference, the level or the two gradients.
String WgslEmitter::sample_extra(const SpirvInstruction &in_inst, const WgslImageOperands &in_operands, const WgslTarget &in_target) {
	switch (in_inst.op) {
		case spv::Op::OpImageGather:
			return String();
		case spv::Op::OpImageDrefGather:
		case spv::Op::OpImageSampleDrefImplicitLod:
			return value(in_inst.operand(4));
		case spv::Op::OpImageSampleProjDrefImplicitLod:
			return projected_reference(in_target.info, in_inst);
		case spv::Op::OpImageSampleProjDrefExplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
			// WGSL compare sampling always reads the base level.
			if (module.op_of(in_operands.lod) != spv::Op::OpConstant || module.defs[in_operands.lod].operand(2) != 0) {
				fail("A compare sample with a level other than zero is not supported.");
			}
			return in_inst.op == spv::Op::OpImageSampleProjDrefExplicitLod ? projected_reference(in_target.info, in_inst) : value(in_inst.operand(4));
		default:
			break;
	}
	if (in_operands.bias != 0) {
		return value(in_operands.bias);
	}
	if (in_operands.grad_x != 0) {
		return value(in_operands.grad_x) + ", " + value(in_operands.grad_y);
	}
	if (in_operands.lod == 0) {
		return String();
	}
	return in_target.depth ? "i32(" + value(in_operands.lod) + ")" : value(in_operands.lod);
}

// The texture, the sampler, the coordinates and then whatever the operands add, in the order WGSL wants them.
String WgslEmitter::sample_arguments(const SpirvInstruction &in_inst, const WgslTarget &in_target, const WgslImageOperands &in_operands) {
	String layer;
	const String coordinates = is_projective(in_inst.op) ? projected_coordinates(in_target.info, in_inst.operand(3)) : texture_coordinates(in_target.info, in_inst.operand(3), layer);
	String args = in_target.texture + ", " + in_target.sampler + ", " + coordinates;
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	const String extra = sample_extra(in_inst, in_operands, in_target);
	if (!extra.is_empty()) {
		append_argument(args, extra);
	}
	if (in_operands.offset != 0) {
		append_argument(args, constant_operand(in_operands.offset));
	}
	return args;
}

// WebGPU does not let a filtering sampler read a depth texture. A plain depth read takes the nearest texel, so textureLoad does the same job.
// The sampler addressing mode is dropped. The texel is clamped to the edge.
String WgslEmitter::depth_read_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target, const WgslImageOperands &in_operands) {
	String layer;
	const String coordinates = is_projective(in_inst.op) ? projected_coordinates(in_target.info, in_inst.operand(3)) : texture_coordinates(in_target.info, in_inst.operand(3), layer);
	const String level = in_operands.lod != 0 ? "i32(" + value(in_operands.lod) + ")" : String("0i");
	const String size = "textureDimensions(" + in_target.texture + ", " + level + ")";
	String texel = "vec2<i32>(floor(" + coordinates + " * vec2<f32>(" + size + ")))";
	if (in_operands.offset != 0) {
		texel = "(" + texel + " + " + constant_operand(in_operands.offset) + ")";
	}
	String args = in_target.texture + ", clamp(" + texel + ", vec2<i32>(0), vec2<i32>(" + size + ") - vec2<i32>(1))";
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	append_argument(args, level);
	return "vec4<f32>(textureLoad(" + args + ")" + READ_DEPTH_TAIL;
}

String WgslEmitter::image_sample_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target) {
	const bool is_depth = in_target.depth;
	const bool dref = is_dref(in_inst.op);
	const bool gather = is_gather(in_inst.op);
	const WgslImageOperands operands = image_operands(in_inst, dref || gather ? 5 : 4);
	if (is_depth && !dref && !gather && in_target.info.dim == spv::Dim::Dim2D) {
		return depth_read_expr(in_inst, in_target, operands);
	}
	const String args = sample_arguments(in_inst, in_target, operands);
	// A color gather names its component first. A depth gather has no component.
	const String component = in_inst.op == spv::Op::OpImageGather && !is_depth ? constant_operand(in_inst.operand(4)) + ", " : String();
	const String call = String(sample_function(in_inst.op, operands)) + "(" + component + args + ")";
	// A depth texture yields one float where SPIR-V expects four.
	return is_depth && !dref && !gather ? "vec4<f32>(" + call + READ_DEPTH_TAIL : call;
}

String WgslEmitter::image_texel_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target) {
	const WgslImageInfo &info = in_target.info;
	const WgslImageOperands operands = image_operands(in_inst, 4);
	String layer;
	// The coordinates of a subpass read are always zero. The texel is the one under the fragment.
	String args = in_target.texture + ", " + (info.subpass ? String("vec2<i32>(subpass_position.xy)") : texture_coordinates(info, in_inst.operand(3), layer));
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	if (info.sampled != 2) {
		// A storage texture has one level. Any other takes a level, or a sample when it is multisampled.
		const uint32_t index = info.multisampled ? operands.sample : operands.lod;
		append_argument(args, index != 0 ? value(index) : String("0i"));
	}
	const String call = "textureLoad(" + args + ")";
	return in_target.depth ? "vec4<f32>(" + call + READ_DEPTH_TAIL : call;
}

String WgslEmitter::image_query_expr(const SpirvInstruction &in_inst, const WgslTarget &in_target) {
	const String &texture = in_target.texture;
	const String result = type_name(in_inst.operand(0));
	switch (in_inst.op) {
		case spv::Op::OpImageQueryLevels:
			return result + "(textureNumLevels(" + texture + "))";
		case spv::Op::OpImageQuerySamples:
			return result + "(textureNumSamples(" + texture + "))";
		default:
			break;
	}
	String dimensions = "textureDimensions(" + texture + (in_inst.op == spv::Op::OpImageQuerySizeLod ? ", " + value(in_inst.operand(3)) : String()) + ")";
	if (in_target.info.arrayed) {
		dimensions = "vec" + number(component_count(in_inst.operand(0))) + "<u32>(" + dimensions + ", textureNumLayers(" + texture + "))";
	}
	return result + "(" + dimensions + ")";
}
