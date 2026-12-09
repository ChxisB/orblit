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
// ConstOffsets and MinLod have no WGSL form, so they are left out and fail as an unknown mask.
constexpr uint32_t OPERANDS_KNOWN = OPERAND_BIAS | OPERAND_LOD | OPERAND_GRAD | OPERAND_CONST_OFFSET | OPERAND_OFFSET | OPERAND_SAMPLE;

// The swizzle that cuts the spatial part off an arrayed coordinate, and the letter of the layer, by spatial size.
const char *const SPATIAL[] = { "", ".x", ".xy", ".xyz" };
const char *const LAYER[] = { ".x", ".y", ".z", ".w" };

const char *const READ_DEPTH_TAIL = ", 0.0f, 0.0f, 1.0f)";

uint32_t spatial_components(spv::Dim p_dim) {
	switch (p_dim) {
		case spv::Dim::Dim1D:
			return 1;
		case spv::Dim::Dim2D:
			return 2;
		default:
			return 3;
	}
}

bool is_dref(spv::Op p_op) {
	return p_op == spv::Op::OpImageSampleDrefImplicitLod || p_op == spv::Op::OpImageSampleDrefExplicitLod || p_op == spv::Op::OpImageDrefGather;
}

bool is_gather(spv::Op p_op) {
	return p_op == spv::Op::OpImageGather || p_op == spv::Op::OpImageDrefGather;
}

const char *sample_function(spv::Op p_op, const WgslImageOperands &p_operands) {
	switch (p_op) {
		case spv::Op::OpImageGather:
			return "textureGather";
		case spv::Op::OpImageDrefGather:
			return "textureGatherCompare";
		case spv::Op::OpImageSampleDrefImplicitLod:
			return "textureSampleCompare";
		case spv::Op::OpImageSampleDrefExplicitLod:
			return "textureSampleCompareLevel";
		default:
			break;
	}
	if (p_operands.bias != 0) {
		return "textureSampleBias";
	}
	if (p_operands.grad_x != 0) {
		return "textureSampleGrad";
	}
	return p_operands.lod != 0 ? "textureSampleLevel" : "textureSample";
}

} // namespace

void WgslEmitter::emit_image(const SpirvInstruction &p_inst) {
	String expr;
	switch (p_inst.op) {
		case spv::Op::OpImageWrite: {
			const WgslOrigin *origin = origin_of(p_inst.operand(0));
			if (origin == nullptr) {
				return;
			}
			String layer;
			String args = texture_name(origin->image) + ", " + texture_coordinates(var_image_info(origin->image), p_inst.operand(1), layer);
			if (!layer.is_empty()) {
				append_argument(args, layer);
			}
			append_argument(args, value(p_inst.operand(2)));
			line("textureStore(" + args + ");");
			return;
		}
		case spv::Op::OpImageSampleImplicitLod:
		case spv::Op::OpImageSampleExplicitLod:
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageGather:
		case spv::Op::OpImageDrefGather:
			expr = image_sample_expr(p_inst);
			break;
		case spv::Op::OpImageFetch:
		case spv::Op::OpImageRead:
			expr = image_texel_expr(p_inst);
			break;
		case spv::Op::OpImageQuerySizeLod:
		case spv::Op::OpImageQuerySize:
		case spv::Op::OpImageQueryLevels:
		case spv::Op::OpImageQuerySamples:
			expr = image_query_expr(p_inst);
			break;
		default:
			fail(describe(p_inst) + " is not supported.");
			return;
	}
	emit_value(p_inst, expr);
}

// Reads the optional operands in the order SPIR-V stores them, which is the order of their mask bits.
WgslImageOperands WgslEmitter::image_operands(const SpirvInstruction &p_inst, uint32_t p_mask_index) {
	WgslImageOperands result;
	const uint32_t mask = p_inst.operand(p_mask_index);
	if ((mask & ~OPERANDS_KNOWN) != 0) {
		fail(describe(p_inst) + " has image operands that are not supported.");
	}
	uint32_t next = p_mask_index + 1;
	if ((mask & OPERAND_BIAS) != 0) {
		result.bias = p_inst.operand(next++);
	}
	if ((mask & OPERAND_LOD) != 0) {
		result.lod = p_inst.operand(next++);
	}
	if ((mask & OPERAND_GRAD) != 0) {
		result.grad_x = p_inst.operand(next++);
		result.grad_y = p_inst.operand(next++);
	}
	if ((mask & (OPERAND_CONST_OFFSET | OPERAND_OFFSET)) != 0) {
		result.offset = p_inst.operand(next++);
	}
	if ((mask & OPERAND_SAMPLE) != 0) {
		result.sample = p_inst.operand(next++);
	}
	return result;
}

const WgslOrigin *WgslEmitter::origin_of(uint32_t p_id) {
	const WgslOrigin *origin = origins.getptr(p_id);
	if (origin == nullptr || origin->image == 0) {
		fail("An image operation uses a texture that does not come from a global resource.");
		return nullptr;
	}
	return origin;
}

WgslImageInfo WgslEmitter::var_image_info(uint32_t p_var) const {
	const uint32_t type = pointee(value_type(p_var));
	return image_info(module.op_of(type) == spv::Op::OpTypeSampledImage ? module.defs[type].operand(1) : type);
}

String WgslEmitter::constant_operand(uint32_t p_id) {
	if (!is_constant(p_id)) {
		fail("An image operand that must be constant is not.");
		return "0";
	}
	return const_expr(p_id);
}

// WGSL takes the layer of an array texture apart from the coordinates. A float layer rounds to the nearest.
String WgslEmitter::texture_coordinates(const WgslImageInfo &p_info, uint32_t p_coord, String &r_layer) {
	const String coord = value(p_coord);
	r_layer = String();
	if (!p_info.arrayed) {
		return coord;
	}
	const uint32_t spatial = spatial_components(p_info.dim);
	const String layer = coord + LAYER[spatial];
	r_layer = scalar_name(component_type(value_type(p_coord))) == "f32" ? "i32(floor(" + layer + " + 0.5f))" : layer;
	return coord + SPATIAL[spatial];
}

// The operand that sits between the layer and the offset: the bias, the reference, the level or the two gradients.
String WgslEmitter::sample_extra(const SpirvInstruction &p_inst, const WgslImageOperands &p_operands, bool p_depth) {
	switch (p_inst.op) {
		case spv::Op::OpImageGather:
			return String();
		case spv::Op::OpImageDrefGather:
		case spv::Op::OpImageSampleDrefImplicitLod:
			return value(p_inst.operand(4));
		case spv::Op::OpImageSampleDrefExplicitLod:
			// WGSL compare sampling always reads the base level.
			if (module.op_of(p_operands.lod) != spv::Op::OpConstant || module.defs[p_operands.lod].operand(2) != 0) {
				fail("A compare sample with a level other than zero is not supported.");
			}
			return value(p_inst.operand(4));
		default:
			break;
	}
	if (p_operands.bias != 0) {
		return value(p_operands.bias);
	}
	if (p_operands.grad_x != 0) {
		return value(p_operands.grad_x) + ", " + value(p_operands.grad_y);
	}
	if (p_operands.lod == 0) {
		return String();
	}
	return p_depth ? "i32(" + value(p_operands.lod) + ")" : value(p_operands.lod);
}

String WgslEmitter::image_sample_expr(const SpirvInstruction &p_inst) {
	const WgslOrigin *origin = origin_of(p_inst.operand(2));
	if (origin == nullptr) {
		return "0";
	}
	const WgslImageInfo info = var_image_info(origin->image);
	const bool depth = is_depth_texture(origin->image, info);
	const bool dref = is_dref(p_inst.op);
	const bool gather = is_gather(p_inst.op);
	const WgslImageOperands operands = image_operands(p_inst, dref || gather ? 5 : 4);
	String layer;
	String args = texture_name(origin->image) + ", " + sampler_name(origin->sampler) + ", " + texture_coordinates(info, p_inst.operand(3), layer);
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	const String extra = sample_extra(p_inst, operands, depth);
	if (!extra.is_empty()) {
		append_argument(args, extra);
	}
	if (operands.offset != 0) {
		append_argument(args, constant_operand(operands.offset));
	}
	// A color gather names its component first. A depth gather has no component.
	const String component = p_inst.op == spv::Op::OpImageGather && !depth ? constant_operand(p_inst.operand(4)) + ", " : String();
	const String call = String(sample_function(p_inst.op, operands)) + "(" + component + args + ")";
	// A depth texture yields one float where SPIR-V expects four.
	return depth && !dref && !gather ? "vec4<f32>(" + call + READ_DEPTH_TAIL : call;
}

String WgslEmitter::image_texel_expr(const SpirvInstruction &p_inst) {
	const WgslOrigin *origin = origin_of(p_inst.operand(2));
	if (origin == nullptr) {
		return "0";
	}
	const WgslImageInfo info = var_image_info(origin->image);
	const WgslImageOperands operands = image_operands(p_inst, 4);
	String layer;
	String args = texture_name(origin->image) + ", " + texture_coordinates(info, p_inst.operand(3), layer);
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	if (info.sampled != 2) {
		// A storage texture has one level. Any other takes a level, or a sample when it is multisampled.
		const uint32_t index = info.multisampled ? operands.sample : operands.lod;
		append_argument(args, index != 0 ? value(index) : String("0i"));
	}
	const String call = "textureLoad(" + args + ")";
	return is_depth_texture(origin->image, info) ? "vec4<f32>(" + call + READ_DEPTH_TAIL : call;
}

String WgslEmitter::image_query_expr(const SpirvInstruction &p_inst) {
	const WgslOrigin *origin = origin_of(p_inst.operand(2));
	if (origin == nullptr) {
		return "0";
	}
	const WgslImageInfo info = var_image_info(origin->image);
	const String texture = texture_name(origin->image);
	const String result = type_name(p_inst.operand(0));
	switch (p_inst.op) {
		case spv::Op::OpImageQueryLevels:
			return result + "(textureNumLevels(" + texture + "))";
		case spv::Op::OpImageQuerySamples:
			return result + "(textureNumSamples(" + texture + "))";
		default:
			break;
	}
	String dimensions = "textureDimensions(" + texture + (p_inst.op == spv::Op::OpImageQuerySizeLod ? ", " + value(p_inst.operand(3)) : String()) + ")";
	if (info.arrayed) {
		dimensions = "vec" + number(component_count(p_inst.operand(0))) + "<u32>(" + dimensions + ", textureNumLayers(" + texture + "))";
	}
	return result + "(" + dimensions + ")";
}
