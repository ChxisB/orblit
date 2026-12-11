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
	return p_op == spv::Op::OpImageSampleDrefImplicitLod || p_op == spv::Op::OpImageSampleDrefExplicitLod || p_op == spv::Op::OpImageDrefGather ||
			p_op == spv::Op::OpImageSampleProjDrefImplicitLod || p_op == spv::Op::OpImageSampleProjDrefExplicitLod;
}

bool is_projective(spv::Op p_op) {
	return p_op >= spv::Op::OpImageSampleProjImplicitLod && p_op <= spv::Op::OpImageSampleProjDrefExplicitLod;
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
		case spv::Op::OpImageSampleProjDrefImplicitLod:
			return "textureSampleCompare";
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageSampleProjDrefExplicitLod:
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
	const WgslOrigin *origin = origin_of(p_inst.operand(p_inst.op == spv::Op::OpImageWrite ? 0 : 2));
	if (origin == nullptr) {
		return;
	}
	if (origin->index != 0 && module.op_of(origin->index) != spv::Op::OpConstant) {
		emit_switched_image(p_inst, *origin);
		return;
	}
	const WgslTarget target = target_of(*origin, origin->index == 0 ? 0 : module.defs[origin->index].operand(2));
	if (p_inst.op == spv::Op::OpImageWrite) {
		line(image_store_text(p_inst, target));
		return;
	}
	const String expr = image_text(p_inst, target);
	if (expr.is_empty()) {
		fail(describe(p_inst) + " is not supported.");
		return;
	}
	emit_value(p_inst, expr);
}

// WGSL has no array of textures that an index can pick from, so each element is a binding of its own.
// An index that is not a constant becomes a switch. The last element also takes an index out of range.
void WgslEmitter::emit_switched_image(const SpirvInstruction &p_inst, const WgslOrigin &p_origin) {
	const bool store = p_inst.op == spv::Op::OpImageWrite;
	const String result = "_" + number(p_inst.operand(1));
	if (!store && !hoisted.has(p_inst.operand(1))) {
		line("var " + result + ": " + type_name(p_inst.operand(0)) + ";");
	}
	const uint32_t count = resource_count(p_origin.image);
	open("switch (" + operand_as(p_origin.index, "u32") + ") {");
	for (uint32_t i = 0; i < count; i++) {
		const WgslTarget target = target_of(p_origin, i);
		open(i + 1 == count ? String("default: {") : "case " + number(i) + "u: {");
		if (store) {
			line(image_store_text(p_inst, target));
		} else {
			const String expr = image_text(p_inst, target);
			if (expr.is_empty()) {
				fail(describe(p_inst) + " is not supported.");
			}
			line(result + " = " + expr + ";");
		}
		close();
	}
	close();
}

String WgslEmitter::image_store_text(const SpirvInstruction &p_inst, const WgslTarget &p_target) {
	String layer;
	String args = p_target.texture + ", " + texture_coordinates(p_target.info, p_inst.operand(1), layer);
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	append_argument(args, value(p_inst.operand(2)));
	return "textureStore(" + args + ");";
}

// The expression for an instruction that yields a value. An empty string means the instruction is not an image one.
String WgslEmitter::image_text(const SpirvInstruction &p_inst, const WgslTarget &p_target) {
	switch (p_inst.op) {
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
			return image_sample_expr(p_inst, p_target);
		case spv::Op::OpImageFetch:
		case spv::Op::OpImageRead:
			return image_texel_expr(p_inst, p_target);
		case spv::Op::OpImageQuerySizeLod:
		case spv::Op::OpImageQuerySize:
		case spv::Op::OpImageQueryLevels:
		case spv::Op::OpImageQuerySamples:
			return image_query_expr(p_inst, p_target);
		default:
			return String();
	}
}

WgslTarget WgslEmitter::target_of(const WgslOrigin &p_origin, uint32_t p_element) const {
	WgslTarget target;
	target.texture = texture_name(p_origin.image) + (p_origin.index == 0 ? String() : "_" + number(p_element));
	target.sampler = sampler_name(p_origin.sampler);
	target.info = var_image_info(p_origin.image);
	target.depth = is_depth_texture(p_origin.image, target.info);
	return target;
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
	const uint32_t type = resource_type(p_var);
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

// A projective sample divides the coordinates and the reference by the component after the coordinates. An array texture has no projective form.
String WgslEmitter::projected_coordinates(const WgslImageInfo &p_info, uint32_t p_coord) {
	const uint32_t spatial = spatial_components(p_info.dim);
	return "(" + value(p_coord) + SPATIAL[spatial] + " / " + value(p_coord) + LAYER[spatial] + ")";
}

String WgslEmitter::projected_reference(const WgslImageInfo &p_info, const SpirvInstruction &p_inst) {
	return "(" + value(p_inst.operand(4)) + " / " + value(p_inst.operand(3)) + LAYER[spatial_components(p_info.dim)] + ")";
}

// The operand that sits between the layer and the offset: the bias, the reference, the level or the two gradients.
String WgslEmitter::sample_extra(const SpirvInstruction &p_inst, const WgslImageOperands &p_operands, const WgslTarget &p_target) {
	switch (p_inst.op) {
		case spv::Op::OpImageGather:
			return String();
		case spv::Op::OpImageDrefGather:
		case spv::Op::OpImageSampleDrefImplicitLod:
			return value(p_inst.operand(4));
		case spv::Op::OpImageSampleProjDrefImplicitLod:
			return projected_reference(p_target.info, p_inst);
		case spv::Op::OpImageSampleProjDrefExplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
			// WGSL compare sampling always reads the base level.
			if (module.op_of(p_operands.lod) != spv::Op::OpConstant || module.defs[p_operands.lod].operand(2) != 0) {
				fail("A compare sample with a level other than zero is not supported.");
			}
			return p_inst.op == spv::Op::OpImageSampleProjDrefExplicitLod ? projected_reference(p_target.info, p_inst) : value(p_inst.operand(4));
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
	return p_target.depth ? "i32(" + value(p_operands.lod) + ")" : value(p_operands.lod);
}

// The texture, the sampler, the coordinates and then whatever the operands add, in the order WGSL wants them.
String WgslEmitter::sample_arguments(const SpirvInstruction &p_inst, const WgslTarget &p_target, const WgslImageOperands &p_operands) {
	String layer;
	const String coordinates = is_projective(p_inst.op) ? projected_coordinates(p_target.info, p_inst.operand(3)) : texture_coordinates(p_target.info, p_inst.operand(3), layer);
	String args = p_target.texture + ", " + p_target.sampler + ", " + coordinates;
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	const String extra = sample_extra(p_inst, p_operands, p_target);
	if (!extra.is_empty()) {
		append_argument(args, extra);
	}
	if (p_operands.offset != 0) {
		append_argument(args, constant_operand(p_operands.offset));
	}
	return args;
}

// WebGPU does not let a filtering sampler read a depth texture. A plain depth read takes the nearest texel, so textureLoad does the same job.
// The sampler addressing mode is dropped. The texel is clamped to the edge.
String WgslEmitter::depth_read_expr(const SpirvInstruction &p_inst, const WgslTarget &p_target, const WgslImageOperands &p_operands) {
	String layer;
	const String coordinates = is_projective(p_inst.op) ? projected_coordinates(p_target.info, p_inst.operand(3)) : texture_coordinates(p_target.info, p_inst.operand(3), layer);
	const String level = p_operands.lod != 0 ? "i32(" + value(p_operands.lod) + ")" : String("0i");
	const String size = "textureDimensions(" + p_target.texture + ", " + level + ")";
	String texel = "vec2<i32>(floor(" + coordinates + " * vec2<f32>(" + size + ")))";
	if (p_operands.offset != 0) {
		texel = "(" + texel + " + " + constant_operand(p_operands.offset) + ")";
	}
	String args = p_target.texture + ", clamp(" + texel + ", vec2<i32>(0), vec2<i32>(" + size + ") - vec2<i32>(1))";
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	append_argument(args, level);
	return "vec4<f32>(textureLoad(" + args + ")" + READ_DEPTH_TAIL;
}

String WgslEmitter::image_sample_expr(const SpirvInstruction &p_inst, const WgslTarget &p_target) {
	const bool is_depth = p_target.depth;
	const bool dref = is_dref(p_inst.op);
	const bool gather = is_gather(p_inst.op);
	const WgslImageOperands operands = image_operands(p_inst, dref || gather ? 5 : 4);
	if (is_depth && !dref && !gather && p_target.info.dim == spv::Dim::Dim2D) {
		return depth_read_expr(p_inst, p_target, operands);
	}
	const String args = sample_arguments(p_inst, p_target, operands);
	// A color gather names its component first. A depth gather has no component.
	const String component = p_inst.op == spv::Op::OpImageGather && !is_depth ? constant_operand(p_inst.operand(4)) + ", " : String();
	const String call = String(sample_function(p_inst.op, operands)) + "(" + component + args + ")";
	// A depth texture yields one float where SPIR-V expects four.
	return is_depth && !dref && !gather ? "vec4<f32>(" + call + READ_DEPTH_TAIL : call;
}

String WgslEmitter::image_texel_expr(const SpirvInstruction &p_inst, const WgslTarget &p_target) {
	const WgslImageInfo &info = p_target.info;
	const WgslImageOperands operands = image_operands(p_inst, 4);
	String layer;
	// The coordinates of a subpass read are always zero. The texel is the one under the fragment.
	String args = p_target.texture + ", " + (info.subpass ? String("vec2<i32>(subpass_position.xy)") : texture_coordinates(info, p_inst.operand(3), layer));
	if (!layer.is_empty()) {
		append_argument(args, layer);
	}
	if (info.sampled != 2) {
		// A storage texture has one level. Any other takes a level, or a sample when it is multisampled.
		const uint32_t index = info.multisampled ? operands.sample : operands.lod;
		append_argument(args, index != 0 ? value(index) : String("0i"));
	}
	const String call = "textureLoad(" + args + ")";
	return p_target.depth ? "vec4<f32>(" + call + READ_DEPTH_TAIL : call;
}

String WgslEmitter::image_query_expr(const SpirvInstruction &p_inst, const WgslTarget &p_target) {
	const String &texture = p_target.texture;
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
	if (p_target.info.arrayed) {
		dimensions = "vec" + number(component_count(p_inst.operand(0))) + "<u32>(" + dimensions + ", textureNumLayers(" + texture + "))";
	}
	return result + "(" + dimensions + ")";
}
